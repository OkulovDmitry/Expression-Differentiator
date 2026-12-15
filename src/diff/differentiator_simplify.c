#include "differentiator_simplify.h"

#include <math.h>
#include <stdlib.h>

#include "differentiator_ops.h"
#include "string.h"
#include "tree_core.h"
#include "tree_defs.h"
#include "tree_dump.h"
#include "tree_ops.h"
#include "tree_validate.h"

enum {
    MAX_NUMBER_OF_SIMPLIFIES = 100,
};

static tree_err_t set_num_child(Node** child_ptr, double val, Node* parent) {
    Node* n = calloc(1, sizeof(Node));
    if (!n) return TREE_NO_MEM;
    n->type          = NUM_TYPE;
    n->data.num_data = val;
    n->key           = 0;
    n->head          = parent;
    *child_ptr       = n;
    return TREE_OK;
}

// сравнение двух поддеревьев на структурное равенство
static bool nodes_equal(const Node* a, const Node* b) {
    if (!a && !b) return true;
    if (!a || !b) return false;
    if (a->type != b->type) return false;

    switch (a->type) {
        case NUM_TYPE:
            return a->data.num_data == b->data.num_data;
        case VAR_TYPE:
            return a->data.var_data == b->data.var_data;
        case OP_TYPE:
            if (a->data.op_data != b->data.op_data) return false;
            return nodes_equal(a->left, b->left) && nodes_equal(a->right, b->right);
        default:
            return false;
    }
}

static tree_err_t count_nodes(Node* n, size_t* count) {
    if (!n) return TREE_OK;
    if (!count) return TREE_OK;

    (*count)++;
    tree_err_t err = TREE_OK;
    err            = count_nodes(n->left, count);
    if (err) {
        return err;
    }
    return count_nodes(n->right, count);
}

static void node_replacement(Node* n, Node* new_n, Tree* t) {  // замена узла
    if (!n || !new_n || !t) return;
    if (n->head) {
        if (n->head->left == n)
            n->head->left = new_n;
        else if (n->head->right == n)
            n->head->right = new_n;
    } else {
        t->root = new_n;  // был корень
        if (new_n) new_n->head = NULL;
    }
}

static bool eval_binary_op(OpType op, double a, double b, double* result) {
    if (!result) return false;
    switch (op) {
        case OP_ADD:
            *result = a + b;
            return true;
        case OP_SUB:
            *result = a - b;
            return true;
        case OP_MUL:
            *result = a * b;
            return true;
        case OP_DIV:
            if (b == 0.0) return false;  // деление на ноль - не упрощаем
            *result = a / b;
            return true;
        case OP_POW:
            *result = pow(a, b);
            return true;
        default:
            return false;
    }
}

static bool eval_unary_operation(OpType op, double a, double* result) {
    if (!result) return false;
    switch (op) {
        case OP_ADD:
            *result = a;
            return true;
        case OP_SUB:
            *result = -a;
            return true;
        case OP_SIN:
            *result = sin(a);
            return true;
        case OP_COS:
            *result = cos(a);
            return true;
        case OP_LN:
            *result = log(a);
            return true;
        default:
            return false;
    }
}

// заменяет узел *node_ptr на его дочерний узел child, уничтожая сам *node_ptr, но не его детей
static tree_err_t replace_with_child(Node** node_ptr, Node* child, Tree* t) {
    if (!node_ptr || !(*node_ptr)) return TREE_OK;
    if (!t) return TREE_OK;
    if (!child) return TREE_OK;

    Node* n = *node_ptr;
    node_replacement(n, child, t);
    child->head = n->head;
    n->left     = NULL;
    n->right    = NULL;
    tree_node_destroy(n);
    *node_ptr = child;
    return TREE_OK;
}

// заменяет узел *node_ptr вместе со всеми его детьми на новый числовой узел со значением val
static tree_err_t replace_with_num(Node** node_ptr, double val, Tree* t) {
    if (!node_ptr || !(*node_ptr)) return TREE_OK;
    if (!t) return TREE_OK;
    Node* n        = *node_ptr;
    Node* new_node = calloc(1, sizeof(Node));
    if (!new_node) return TREE_NO_MEM;

    new_node->type          = NUM_TYPE;
    new_node->data.num_data = val;
    new_node->key           = n->key;
    new_node->head          = n->head;

    node_replacement(n, new_node, t);
    tree_node_destroy(n);  // тут дети не обнуляются, они корректно удаляются вместе с n
    *node_ptr = new_node;
    return TREE_OK;
}

/* ==================== Макросы доступа и проверок ========================== */
#define L_(node) ((node)->left)
#define R_(node) ((node)->right)
#define VAL_(node) ((node)->data.num_data)
#define OP_(node) ((node)->data.op_data)
#define IS_OP_(node) op((node) && (node)->type == OP_TYPE && OP_(node) == op)
#define EQUAL_(a, b) nodes_equal((a), (b))
// требует err в области видимости
#define ERR_ *err

/* ==================== Макросы перестройки дерева =========================== */
/* ожидают в области видимости: Node** node_ptr, Tree* t*/
#define TO_CHILD_(child) replace_with_child(node_ptr, (child), t)
#define TO_NUM_(val) replace_with_num(node_ptr, (double)(val), t)
#define SET_LEFT_NUM_(val)                                         \
    do {                                                           \
        ERR_ = replace_with_num(&L_(*node_ptr), (double)(val), t); \
        if (ERR_) return ERR_;                                     \
    } while (0)
#define SET_RIGHT_NUM_(val)                                        \
    do {                                                           \
        ERR_ = replace_with_num(&R_(*node_ptr), (double)(val), t); \
        if (ERR_) return ERR_;                                     \
    } while (0)
#define SET_LEFT_CHILD_(node)                               \
    do {                                                    \
        ERR_ = replace_with_child(&L_(*node_ptr), node, t); \
        if (ERR_) return ERR_;                              \
    } while (0)
#define SET_RIGHT_CHILD_(node)                              \
    do {                                                    \
        ERR_ = replace_with_child(&R_(*node_ptr), node, t); \
        if (ERR_) return ERR_;                              \
    } while (0)

/* ==================== Макросы функций ===================== */
// ожидают в области видимости: Node* n, Node** node_ptr, Tree* t, tree_err_t* err
#define EXTRACT_ADD_ extract_common_factor_add(n, node_ptr, t, err)
#define EXTRACT_SUB_ extract_common_factor_sub(n, node_ptr, t, err)
#define NESTED_MUL_ simplify_nested_mul(n, node_ptr, t, err);

static tree_err_t simplify_consts(Node* n, Node** node_ptr, Tree* t, bool* flag) {
    if (!n || !node_ptr || !(*node_ptr) || !t) return TREE_OK;
    double res = 0;
    if (is_num(L_(n)) && is_num(R_(n)) && eval_binary_op(OP_(n), VAL_(L_(n)), VAL_(R_(n)), &res)) {
        *flag = true;
        return TO_NUM_(res);
    }
    if (is_null(L_(n)) && is_num(R_(n)) && eval_unary_operation(OP_(n), VAL_(R_(n)), &res)) {
        *flag = true;
        return TO_NUM_(res);
    }

    *flag = false;
    return TREE_OK;
}

static tree_err_t extract_common_factor_add(Node* n, Node** node_ptr, Tree* t, tree_err_t* err) {
    if (!n || !node_ptr || !(*node_ptr) || !t || !err) return TREE_OK;
    Node* u = n->left;
    Node* v = n->right;
    double coeff1, coeff2;
    Node* base1;
    Node* base2;

    if (is_num(L_(u))) {
        coeff1 = VAL_(L_(u));
        base1  = R_(u);
    } else {
        coeff1 = VAL_(R_(u));
        base1  = L_(u);
    }
    if (is_num(L_(v))) {
        coeff2 = VAL_(L_(v));
        base2  = R_(v);
    } else {
        coeff2 = VAL_(R_(v));
        base2  = L_(v);
    }

    if (EQUAL_(base1, base2)) {
        double coeff = coeff1 + coeff2;
        if (coeff == 0) return TO_NUM_(0);

        if (base1 == L_(u))
            L_(u) = NULL;
        else
            R_(u) = NULL;

        if (base2 == L_(v))
            L_(v) = NULL;
        else
            R_(v) = NULL;

        tree_node_destroy(u);
        tree_node_destroy(v);

        OP_(*node_ptr) = OP_MUL;
        L_(*node_ptr)  = NULL;
        R_(*node_ptr)  = NULL;

        ERR_ = set_num_child(&L_(*node_ptr), coeff, *node_ptr);
        if (ERR_) {
            tree_node_destroy(base1);
            return ERR_;
        }

        R_(*node_ptr) = base1;
        base1->head   = *node_ptr;

        return TREE_OK;
    }
    return TREE_OK;
}

static tree_err_t simplify_add(Node* n, Node** node_ptr, Tree* t, tree_err_t* err) {
    if (!n || !node_ptr || !(*node_ptr) || !t || !err) return TREE_OK;

    Node* u = L_(n);
    Node* v = R_(n);

    // NULL + 0 -> 0
    if (is_null(u) && is_zero(v)) return TO_CHILD_(v);
    // 0 + v -> v (заменяем весь узел n на v)
    if (is_zero(u)) return TO_CHILD_(v);
    // u + 0 → u
    if (is_zero(v)) return TO_CHILD_(u);
    // u + u -> 2 * u
    if (nodes_equal(u, v)) {
        SET_LEFT_NUM_(2.0);
        if (ERR_) return ERR_;
        OP_(n) = OP_MUL;
        return TREE_OK;
    }
    // coeff1 * base + coeff2 * base -> (coeff1 + coeff2) * base
    if (is_mul(u) && is_mul(v) && (is_num(L_(u)) || is_num(R_(u))) && (is_num(L_(v)) || is_num(R_(v))))
        return EXTRACT_ADD_;

    // a/c + b/c
    if (u && v &&
        u->type == OP_TYPE && OP_(u) == OP_DIV &&
        v->type == OP_TYPE && OP_(v) == OP_DIV &&
        nodes_equal(R_(u), R_(v))) {  // одинаковые знаменатели

        Node* common_den = R_(u);
        Node* num_u      = L_(u);
        Node* num_v      = L_(v);

        // отцепляем детей от u и v
        L_(u) = R_(u) = NULL;
        L_(v) = R_(v) = NULL;
        tree_node_destroy(u);
        tree_node_destroy(v);

        // создаем ADD(num_u, num_v)
        Node* new_add = calloc(1, sizeof(Node));
        if (!new_add) return TREE_NO_MEM;
        new_add->type         = OP_TYPE;
        new_add->data.op_data = OP_ADD;
        new_add->left         = num_u;
        if (num_u) num_u->head = new_add;
        new_add->right = num_v;
        if (num_v) num_v->head = new_add;

        // превращаем текущий узел в DIV(new_add, common_den)
        OP_(*node_ptr) = OP_DIV;
        L_(*node_ptr)  = new_add;
        new_add->head  = *node_ptr;
        R_(*node_ptr)  = common_den;
        if (common_den) common_den->head = *node_ptr;

        return TREE_OK;
    }

    return TREE_OK;
}

static tree_err_t simplify_nested_mul(Node* n, Node** node_ptr, Tree* t, tree_err_t* err) {
    if (!n || !node_ptr || !(*node_ptr) || !t || !err) return TREE_OK;
    Node* u = L_(n);
    Node* v = R_(n);
    Node* coeff1;
    Node* coeff2;
    Node* mul2;

    if (is_num(u)) {
        coeff1 = u;
        mul2   = v;
        coeff2 = (is_num(L_(v))) ? L_(v) : (is_num(R_(v))) ? R_(v)
                                                           : NULL;
    } else {
        coeff1 = v;
        coeff2 = (is_num(L_(u))) ? L_(u) : (is_num(R_(u))) ? R_(u)
                                                           : NULL;
        mul2   = u;
    }

    // coeff1 * (coeff2 * base) -> (coeff1 * coeff2) * base
    if (coeff2 != NULL && mul2 != NULL) {
        double new_coeff = VAL_(coeff2) * VAL_(coeff1);

        // отцепляем coeff1 от родителя
        if (coeff1 == L_(n))
            L_(n) = NULL;
        else
            R_(n) = NULL;
        tree_node_destroy(coeff1);

        ERR_ = TO_CHILD_(mul2);
        if (*err) return *err;

        coeff2->data.num_data = new_coeff;
        if (new_coeff == 0) return TO_NUM_(0.0);
        return TREE_OK;
    }
    return TREE_OK;
}

static tree_err_t simplify_mul(Node* n, Node** node_ptr, Tree* t, tree_err_t* err) {
    if (!n || !node_ptr || !(*node_ptr) || !t || !err) return TREE_OK;

    Node* u = L_(n);
    Node* v = R_(n);

    // 0 * v = 0, u * 0 = 0
    if (is_zero(u) || is_zero(v)) return TO_NUM_(0.0);
    // 1 * v -> v
    if (is_one(u)) return TO_CHILD_(v);
    // u * 1 → u
    if (is_one(v)) {
        return TO_CHILD_(u);
    }
    // coeff1 * (coeff2 * base) -> (coeff1 * coeff2) * base
    if ((is_num(u) || is_num(v)) && (is_mul(u) || is_mul(v)))
        return NESTED_MUL_;
    // u * num -> num * u
    if (u && u->type != NUM_TYPE && v && v->type == NUM_TYPE) {
        L_(*node_ptr) = v;
        R_(*node_ptr) = u;
    }

    // x * x -> x^2
    if (u && v && nodes_equal(u, v)) {
        Node* base     = u;
        Node* old_head = n->head;
        int old_key    = n->key;
        bool was_left  = (old_head && old_head->left == n);

        // отцепляем детей и уничтожаем n
        L_(n) = NULL;
        R_(n) = NULL;
        tree_node_destroy(n);
        tree_node_destroy(v);

        Node* new_node = calloc(1, sizeof(Node));
        if (!new_node) {
            tree_node_destroy(base);
            return TREE_NO_MEM;
        }
        new_node->type         = OP_TYPE;
        new_node->data.op_data = OP_POW;
        new_node->key          = old_key;
        new_node->head         = old_head;
        new_node->left         = base;
        if (base) base->head = new_node;

        Node* num = calloc(1, sizeof(Node));
        if (!num) {
            free(new_node);
            tree_node_destroy(base);
            return TREE_NO_MEM;
        }
        num->type          = NUM_TYPE;
        num->data.num_data = 2.0;
        num->key           = 0;
        num->head          = new_node;
        new_node->right    = num;

        if (old_head) {
            if (was_left)
                old_head->left = new_node;
            else
                old_head->right = new_node;
        } else {
            t->root = new_node;
        }
        *node_ptr = new_node;
        return TREE_OK;
    }

    // MUL(DIV(a, b), c) -> DIV(MUL(a, c), b)
    // это позволяет упрощать выражения типа (2*x^2*2/x) * x^3
    if (u && u->type == OP_TYPE && OP_(u) == OP_DIV) {
        Node* div_num = L_(u);
        Node* div_den = R_(u);

        // отцепляем детей от u
        L_(u) = R_(u) = NULL;
        tree_node_destroy(u);

        // создаем MUL(a, c)
        Node* new_mul = calloc(1, sizeof(Node));
        if (!new_mul) return TREE_NO_MEM;
        new_mul->type         = OP_TYPE;
        new_mul->data.op_data = OP_MUL;
        new_mul->left         = div_num;
        if (div_num) div_num->head = new_mul;
        new_mul->right = v;
        if (v) v->head = new_mul;

        // создаем DIV(MUL(a,c), b)
        OP_(*node_ptr) = OP_DIV;
        L_(*node_ptr)  = new_mul;
        new_mul->head  = *node_ptr;
        R_(*node_ptr)  = div_den;
        if (div_den) div_den->head = *node_ptr;

        return TREE_OK;
    }

    // MUL(MUL(num, a), b) -> MUL(num, MUL(a, b))
    if (u && u->type == OP_TYPE && OP_(u) == OP_MUL && is_num(L_(u)) && v && !is_num(v)) {
        Node* num = L_(u);
        Node* a   = R_(u);
        Node* b   = v;

        L_(u) = NULL;
        R_(u) = NULL;

        L_(n) = NULL;
        R_(n) = NULL;
        tree_node_destroy(u);

        // создаём MUL(a, b)
        Node* inner = calloc(1, sizeof(Node));
        if (!inner) return TREE_NO_MEM;
        inner->type         = OP_TYPE;
        inner->data.op_data = OP_MUL;
        inner->key          = 0;
        inner->left         = a;
        if (a) a->head = inner;
        inner->right = b;
        if (b) b->head = inner;
        inner->head = n;

        // перестраиваем n в MUL(num, inner)
        OP_(n) = OP_MUL;
        L_(n)  = num;
        if (num) num->head = n;
        R_(n) = inner;

        return TREE_OK;
    }

    // аналогично для MUL(c, DIV(a, b)) -> DIV(MUL(c, a), b)
    if (v && v->type == OP_TYPE && OP_(v) == OP_DIV) {
        Node* div_num = L_(v);
        Node* div_den = R_(v);

        L_(v) = R_(v) = NULL;
        tree_node_destroy(v);

        Node* new_mul = calloc(1, sizeof(Node));
        if (!new_mul) return TREE_NO_MEM;
        new_mul->type         = OP_TYPE;
        new_mul->data.op_data = OP_MUL;
        new_mul->left         = u;
        if (u) u->head = new_mul;
        new_mul->right = div_num;
        if (div_num) div_num->head = new_mul;

        OP_(*node_ptr) = OP_DIV;
        L_(*node_ptr)  = new_mul;
        new_mul->head  = *node_ptr;
        R_(*node_ptr)  = div_den;
        if (div_den) div_den->head = *node_ptr;

        return TREE_OK;
    }

    return TREE_OK;
}

static tree_err_t extract_common_factor_sub(Node* n, Node** node_ptr, Tree* t, tree_err_t* err) {
    if (!n || !node_ptr || !(*node_ptr) || !t || !err) return TREE_OK;
    Node* u = L_(n);
    Node* v = R_(n);
    double coeff1, coeff2;
    Node* base1;
    Node* base2;

    if (is_num(L_(u))) {
        coeff1 = VAL_(L_(u));
        base1  = R_(u);
    } else {
        coeff1 = VAL_(R_(u));
        base1  = L_(u);
    }
    if (is_num(L_(v))) {
        coeff2 = VAL_(L_(v));
        base2  = R_(v);
    } else {
        coeff2 = VAL_(R_(v));
        base2  = L_(v);
    }

    if (EQUAL_(base1, base2)) {
        double coeff = coeff1 - coeff2;
        if (coeff == 0) return TO_NUM_(0.0);

        // отцепляем base1 от u
        if (base1 == L_(u))
            L_(u) = NULL;
        else
            R_(u) = NULL;

        // отцепляем base2 от v
        if (base2 == L_(v))
            L_(v) = NULL;
        else
            R_(v) = NULL;

        // уничтожаем u и v
        tree_node_destroy(u);
        tree_node_destroy(v);

        // перестраиваем в умножение
        OP_(*node_ptr) = OP_MUL;
        L_(*node_ptr)  = NULL;
        R_(*node_ptr)  = NULL;

        ERR_ = set_num_child(&L_(*node_ptr), coeff, *node_ptr);
        if (ERR_) {
            tree_node_destroy(base1);
            return ERR_;
        }

        R_(*node_ptr) = base1;
        base1->head   = *node_ptr;

        return TREE_OK;
    }
    return TREE_OK;
}

static tree_err_t simplify_sub(Node* n, Node** node_ptr, Tree* t, tree_err_t* err) {
    if (!n || !node_ptr || !(*node_ptr) || !t || !err) return TREE_OK;

    Node* u = L_(n);
    Node* v = R_(n);

    // NULL - 0 -> 0
    if (is_null(u) && is_zero(v)) return TO_CHILD_(v);
    // u - 0 → u
    if (is_zero(v)) return TO_CHILD_(u);
    // u - u → 0
    if (nodes_equal(u, v)) return TO_NUM_(0.0);
    // coeff1 * base - coeff2 * base -> (coeff1 - coeff2) * base
    if (is_mul(u) && is_mul(v) && (is_num(L_(u)) || is_num(R_(u))) && (is_num(L_(v)) || is_num(R_(v))))
        return EXTRACT_SUB_;

    return TREE_OK;
}

static tree_err_t simplify_div(Node* n, Node** node_ptr, Tree* t, tree_err_t* err) {
    Node* u = L_(n);
    Node* v = R_(n);

    // u / 1 -> u
    if (is_one(v)) return TO_CHILD_(u);
    // 0 / v -> 0
    if (is_zero(u) && !(is_zero(v))) return TO_NUM_(0.0);
    // u / u -> 1
    if (EQUAL_(u, v)) {
        //printf("key of first: %i  key of second: %i\n", u->key, v->key);
        return TO_NUM_(1.0);
    }
    // (coeff * base1) / (coeff * base2) -> base1 / base2
    if ((u->type == OP_TYPE && OP_(u) == OP_MUL) && (v->type == OP_TYPE && OP_(v) == OP_MUL) && (EQUAL_(L_(u), L_(v)) || EQUAL_(L_(u), R_(v)) || EQUAL_(R_(u), L_(v)) || EQUAL_(R_(u), R_(v)))) {
        Node* base1;
        Node* base2;
        if (EQUAL_(L_(u), L_(v))) {
            base1 = R_(u);
            base2 = R_(v);
        } else if (EQUAL_(L_(u), R_(v))) {
            base1 = R_(u);
            base2 = L_(v);
        } else if (EQUAL_(R_(u), L_(v))) {
            base1 = L_(u);
            base2 = R_(v);
        } else {
            base1 = L_(u);
            base2 = L_(v);
        }

        SET_LEFT_CHILD_(base1);
        if (ERR_) return ERR_;
        SET_RIGHT_CHILD_(base2);

        return ERR_;
    }
    // coeff / (coeff * base) -> 1 / base
    if (v->type == OP_TYPE && OP_(v) == OP_MUL && (EQUAL_(u, R_(v)) || EQUAL_(u, L_(v)))) {
        Node* base;

        if (EQUAL_(u, R_(v)))
            base = L_(v);
        else
            base = R_(v);

        SET_RIGHT_CHILD_(base);
        if (ERR_) return ERR_;
        SET_LEFT_NUM_(1.0);
        return ERR_;
    }
    // (coeff * base) / coeff -> base
    if (u->type == OP_TYPE && OP_(u) == OP_MUL && (EQUAL_(L_(u), v) || EQUAL_(R_(u), v))) {
        Node* base;

        if (EQUAL_(L_(u), v))
            base = R_(u);
        else
            base = L_(u);

        return TO_CHILD_(base);
    }
    // x^a / x -> x^(a-1)
    if (u && v &&
        u->type == OP_TYPE && OP_(u) == OP_POW &&
        v->type == VAR_TYPE &&
        nodes_equal(L_(u), v) &&
        is_num(R_(u))) {
        double new_exp = VAL_(R_(u)) - 1.0;
        Node* base     = L_(u);

        Node* old_head = n->head;
        int old_key    = n->key;

        L_(u) = R_(u) = NULL;
        tree_node_destroy(u);
        tree_node_destroy(v);

        L_(n) = NULL;
        R_(n) = NULL;

        if (new_exp == 0.0) {
            // x^0 -> 1
            tree_node_destroy(n);
            tree_node_destroy(base);
            Node* num = calloc(1, sizeof(Node));
            if (!num) return TREE_NO_MEM;
            num->type          = NUM_TYPE;
            num->data.num_data = 1.0;
            num->key           = old_key;
            num->head          = old_head;
            if (old_head) {
                if (old_head->left == n)
                    old_head->left = num;
                else if (old_head->right == n)
                    old_head->right = num;
            } else {
                t->root = num;
            }
            *node_ptr = num;
            return TREE_OK;

        } else if (new_exp == 1.0) {
            // x^1 -> x (просто поднимаем base)
            tree_node_destroy(n);
            base->key  = old_key;
            base->head = old_head;
            if (old_head) {
                if (old_head->left == n)
                    old_head->left = base;
                else if (old_head->right == n)
                    old_head->right = base;
            } else {
                t->root = base;
            }
            *node_ptr = base;
            return TREE_OK;

        } else {
            // x^(a-1)
            OP_(n) = OP_POW;
            L_(n)  = base;
            if (base) base->head = n;

            Node* num = calloc(1, sizeof(Node));
            if (!num) {
                tree_node_destroy(n);
                tree_node_destroy(base);
                return TREE_NO_MEM;
            }
            num->type          = NUM_TYPE;
            num->data.num_data = new_exp;
            num->key           = 0;
            num->head          = n;
            R_(n)              = num;

            *node_ptr = n;
            return TREE_OK;
        }
    }

    return TREE_OK;
}

static tree_err_t simplify_pow(Node* n, Node** node_ptr, Tree* t, tree_err_t* err) {
    Node* u = L_(n);
    Node* v = R_(n);

    // u^1 -> u
    if (is_one(v)) return TO_CHILD_(u);
    // u^0 -> 1
    if (is_zero(v)) return TO_NUM_(1.0);
    // 1^v -> 1
    if (is_one(u)) return TO_NUM_(1.0);
    // 0^v -> 0
    if (is_zero(u) && !is_zero(v)) return TO_NUM_(0.0);
    return TREE_OK;
}

/* ----- Рекурсивное упрощение поддерева ----- */
// Упрощает поддерево, на которое указывает *node_ptr.
static tree_err_t simplify_node(Node** node_ptr, Tree* t, bool* is_tree_modified) {
    if (!t) return TREE_OK;
    if (!node_ptr || !*node_ptr) return TREE_OK;
    Node* n           = *node_ptr;
    *is_tree_modified = false;

    tree_err_t err = TREE_OK;

    // Упрощаем левого ребенка
    if (L_(n)) {
        bool left_mode = false;
        err            = simplify_node(&(L_(n)), t, &left_mode);
        if (err) return err;
        if (left_mode) {
            *is_tree_modified = true;
            return TREE_OK;
        }
    }

    // Упрощаем правого ребенка
    if (R_(n)) {
        bool right_mode = false;
        err             = simplify_node(&(R_(n)), t, &right_mode);
        if (err) return err;
        if (right_mode) {
            *is_tree_modified = true;
            return TREE_OK;
        }
    }

    if (n->type != OP_TYPE) return TREE_OK;

    Node* orig_n  = *node_ptr;
    OpType orig_t = OP_(*node_ptr);
    OpType op     = OP_(n);

    // Свертка констант
    bool simplified_consts = false;
    err                    = simplify_consts(n, node_ptr, t, &simplified_consts);
    if (err) return err;
    if (simplified_consts) {
        *is_tree_modified = true;
        return TREE_OK;
    }

    switch (op) {
        case OP_ADD:
            err = simplify_add(n, node_ptr, t, &err);
            break;
        case OP_MUL:
            err = simplify_mul(n, node_ptr, t, &err);
            break;
        case OP_SUB:
            err = simplify_sub(n, node_ptr, t, &err);
            break;
        case OP_DIV:
            err = simplify_div(n, node_ptr, t, &err);
            break;
        case OP_POW:
            err = simplify_pow(n, node_ptr, t, &err);
            break;
        default:
            break;
    }

    if (err) return err;
    if (orig_n != (*node_ptr) || orig_t != OP_(*node_ptr)) {
        *is_tree_modified = true;
        return TREE_OK;
    }

    return TREE_OK;
}

tree_err_t tree_simplify(Tree* t, const char* mode, const char* tex_name) {
    if (!t || !t->root) return TREE_OK;

    bool number_of_simplifies = true;
    tree_err_t err            = TREE_OK;

    if (mode && !strcmp(mode, "ALL")) {
        int i = 0;
        while (number_of_simplifies && i < MAX_NUMBER_OF_SIMPLIFIES) {
            err = simplify_node(&t->root, t, &number_of_simplifies);
            if (err != TREE_OK) return err;
            if (number_of_simplifies) {
                char simplify_name[256];
                snprintf(simplify_name, sizeof(simplify_name), "SIMPLIFY_NUMBER_%i", i + 1);
                tree_dump_graph_at(simplify_name, t, __FILE__, __LINE__, "simplify_node");
                if (tex_name != NULL) {
                    tree_renumber(t);
                    t->size = 0;
                    count_nodes(t->root, &t->size);

                    char simp_msg[512];
                    snprintf(simp_msg, sizeof(simp_msg), "\\textbf{Шаг упрощения %d:} %s", i + 1, get_random_simp_phrase());
                    latex_tree_dump(tex_name, t, simp_msg);
                }
            }
            i++;
        }
    } else {
        err = simplify_node(&t->root, t, &number_of_simplifies);
    }

    //tree_dump_graph_at("DERIVATIVE", t, __FILE__, __LINE__, "main");
    //system("start chrome http://localhost:8000/logs/html/log.html");

    if (err != TREE_OK) return err;

    t->size = 0;
    err     = count_nodes(t->root, &t->size);
    if (err) return err;

    tree_renumber(t);

    return TREE_OK;
}