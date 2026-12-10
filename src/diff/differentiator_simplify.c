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
    MAX_NUMBER_OF_SIMPLIFIES = 20,
};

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
            if (b == 0.0) return false;  // деление на ноль — не упрощаем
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

// Заменяет узел *node_ptr на его дочерний узел child, уничтожая сам *node_ptr, но не его детей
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

// Заменяет узел *node_ptr вместе со всеми его детьми на новый числовой узел со значением val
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
#define IS_OP_(node) , op((node) && (node)->type == OP_TYPE && OP_(node) == op)
#define EQUAL_(a, b) nodes_equal((a), (b))

/* ==================== Макросы перестройки дерева =========================== */
/* Ожидают в области видимости: Node** node_ptr, Tree* t*/
#define TO_CHILD_(child) return replace_with_child(node_ptr, (child), t)
#define TO_NUM_(val) return replace_with_NUM(node_ptr, (double)(val), t)
#define SET_LEFT_NUM_(v)                                                                   \
    do {                                                                                   \
        tree_err_t _e = replace_with_num(&L_(node_ptr), (double)(v), t) if (_e) return _e; \
    } while (0)

static tree_err_t simplify_consts(Node* n, Node** node_ptr, Tree* t, bool* flag) {
    if (!n || !node_ptr || !(*node_ptr) || !t) return TREE_OK;
    OpType op  = n->data.op_data;
    Node* u    = n->left;
    Node* v    = n->right;
    double res = 0;
    if (is_num(u) && is_num(v) && eval_binary_op(op, u->data.num_data, v->data.num_data, &res)) {
        *flag = true;
        return replace_with_num(node_ptr, res, t);
    }
    if (is_null(u) && is_num(v) && eval_unary_operation(op, v->data.num_data, &res)) {
        *flag = true;
        return replace_with_num(node_ptr, res, t);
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
    if (is_num(u->left)) {
        coeff1 = u->left->data.num_data;
        base1  = u->right;
    } else {
        coeff1 = u->right->data.num_data;
        base1  = u->left;
    }

    if (is_num(v->left)) {
        coeff2 = v->left->data.num_data;
        base2  = v->right;
    } else {
        coeff2 = v->right->data.num_data;
        base2  = v->left;
    }

    if (nodes_equal(base1, base2)) {
        // coeff1 * base + coeff2 * base -> (coeff1 + coeff2) * base
        double coeff = coeff1 + coeff2;
        if (coeff == 0) return replace_with_num(node_ptr, 0.0, t);
        // делам v правым ребенком a base2 правым через перенос
        // left заменяем на число а base2 переносим в правого ребенка текущего узола
        Node* saved_base = base2;
        if (base2 == v->left)
            v->left = NULL;
        else
            v->right = NULL;

        (*node_ptr)->data.op_data = OP_MUL;
        *err                      = replace_with_num(&((*node_ptr)->left), coeff, t);
        if (*err) tree_node_destroy(saved_base);

        tree_node_destroy((*node_ptr)->right);
        (*node_ptr)->right = saved_base;
        saved_base->head   = *node_ptr;
        return *err;
    }

    return TREE_OK;
}

static tree_err_t simplify_add(Node* n, Node** node_ptr, Tree* t, tree_err_t* err) {
    if (!n || !node_ptr || !(*node_ptr) || !t || !err) return TREE_OK;

    Node* u = n->left;
    Node* v = n->right;

    // NULL + 0 -> 0
    if (is_null(u) && is_zero(v)) return replace_with_child(node_ptr, v, t);
    // 0 + v -> v (заменяем весь узел n на v)
    if (is_zero(u)) return replace_with_child(node_ptr, v, t);
    // u + 0 → u
    if (is_zero(v)) return replace_with_child(node_ptr, u, t);
    // u + u -> 2 * u
    if (nodes_equal(u, v)) {
        *err = replace_with_num(&((*node_ptr)->left), 2.0, t);
        if (*err) return *err;
        n->data.op_data = OP_MUL;
        return TREE_OK;
    }
    // coeff1 * base + coeff2 * base -> (coeff1 + coeff2) * base
    if (is_mul(u) && is_mul(v) && (is_num(u->left) || is_num(u->right)) && (is_num(v->left) || is_num(v->right)))
        return extract_common_factor_add(n, node_ptr, t, err);

    return TREE_OK;
}

static tree_err_t simplify_nested_mul(Node* n, Node** node_ptr, Tree* t, tree_err_t* err) {
    if (!n || !node_ptr || !(*node_ptr) || !t || !err) return TREE_OK;
    Node* u = n->left;
    Node* v = n->right;

    Node* coeff1;
    Node* coeff2;
    Node* mul2;
    if (is_num(u)) {
        coeff1 = u;
        mul2   = v;
        coeff2 = (is_num(v->left)) ? v->left : (is_num(v->right)) ? v->right
                                                                  : NULL;
    } else {
        coeff1 = v;
        coeff2 = (is_num(u->left)) ? u->left : (is_num(u->right)) ? u->right
                                                                  : NULL;
        mul2   = u;
    }
    // coeff1 * (coeff2 * base) -> (coeff1 * coeff2) * base
    if (coeff2 != NULL && mul2 != NULL) {
        double new_coeff = coeff2->data.num_data * coeff1->data.num_data;
        *err             = replace_with_child(node_ptr, mul2, t);
        if (*err) return *err;
        coeff2->data.num_data = new_coeff;
        if (new_coeff == 0) replace_with_num(node_ptr, 0.0, t);
        return TREE_OK;
    }

    return TREE_OK;
}

static tree_err_t simplify_mul(Node* n, Node** node_ptr, Tree* t, tree_err_t* err) {
    if (!n || !node_ptr || !(*node_ptr) || !t || !err) return TREE_OK;

    Node* u = n->left;
    Node* v = n->right;

    // 0 * v = 0, u * 0 = 0
    if (is_zero(u) || is_zero(v)) return replace_with_num(node_ptr, 0.0, t);
    // 1 * v -> v
    if (is_one(u)) return replace_with_child(node_ptr, v, t);
    // u * 1 → u
    if (is_one(v)) {
        return replace_with_child(node_ptr, u, t);
    }
    // coeff1 * (coeff2 * base) -> (coeff1 * coeff2) * base
    if ((is_num(u) || is_num(v)) && (is_mul(u) || is_mul(v)))
        simplify_nested_mul(n, node_ptr, t, err);
    // u * num -> num * u
    if (u->type != NUM_TYPE && v->type == NUM_TYPE) {
        (*node_ptr)->left  = v;
        (*node_ptr)->right = u;
    }

    return TREE_OK;
}

static tree_err_t extract_common_factor_sub(Node* n, Node** node_ptr, Tree* t, tree_err_t* err) {
    if (!n || !node_ptr || !(*node_ptr) || !t || !err) return TREE_OK;
    Node* u = n->left;
    Node* v = n->right;
    double coeff1, coeff2;
    Node* base1;
    Node* base2;
    if (is_num(u->left)) {
        coeff1 = u->left->data.num_data;
        base1  = u->right;
    } else {
        coeff1 = u->right->data.num_data;
        base1  = u->left;
    }

    if (is_num(v->left)) {
        coeff2 = v->left->data.num_data;
        base2  = v->right;
    } else {
        coeff2 = v->right->data.num_data;
        base2  = v->left;
    }

    if (nodes_equal(base1, base2)) {
        // coeff1 * base - coeff2 * base -> (coeff1 - coeff2) * base
        double coeff = coeff1 + coeff2;
        if (coeff == 0) return replace_with_num(node_ptr, 0.0, t);
        // делам v правым ребенком a base2 правым через перенос
        // left заменяем на число а base2 переносим в правого ребенка текущего узола
        Node* saved_base = base2;
        if (base2 == v->left)
            v->left = NULL;
        else
            v->right = NULL;

        (*node_ptr)->data.op_data = OP_MUL;
        *err                      = replace_with_num(&((*node_ptr)->left), coeff, t);
        if (*err) tree_node_destroy(saved_base);

        tree_node_destroy((*node_ptr)->right);
        (*node_ptr)->right = saved_base;
        saved_base->head   = *node_ptr;
        return *err;
    }

    return TREE_OK;
}

static tree_err_t simplify_sub(Node* n, Node** node_ptr, Tree* t, tree_err_t* err) {
    if (!n || !node_ptr || !(*node_ptr) || !t || !err) return TREE_OK;

    Node* u = n->left;
    Node* v = n->right;

    // NULL - 0 -> 0
    if (is_null(u) && is_zero(v)) return replace_with_child(node_ptr, v, t);
    // u - 0 → u
    if (is_zero(v)) return replace_with_child(node_ptr, u, t);
    // u - u → 0
    if (nodes_equal(u, v)) return replace_with_num(node_ptr, 0.0, t);
    // coeff1 * base - coeff2 * base -> (coeff1 - coeff2) * base
    if (is_mul(u) && is_mul(v) && (is_num(u->left) || is_num(u->right)) && (is_num(v->left) || is_num(v->right)))
        return extract_common_factor_sub(n, node_ptr, t, err);

    return TREE_OK;
}

/* ----- Рекурсивное упрощение поддерева ----- */
// Упрощает поддерево, на которое указывает *node_ptr.
// Может заменить узел на другой (например, +(x,0) → x).
static tree_err_t simplify_node(Node** node_ptr, Tree* t, bool* is_tree_modified) {
    if (!t) return TREE_OK;
    if (!node_ptr || !*node_ptr) return TREE_OK;
    Node* n           = *node_ptr;
    *is_tree_modified = false;

    //tree_dump_graph_at("LAST TREE IN SIMPLIFY NODE", t, __FILE__, __LINE__, "simplify_node");
    //printf("key of current node: %i\n", (*node_ptr)->key);

    tree_err_t err = TREE_OK;
    // сначала упрощаем детей
    Node* cur_left_node  = n->left;
    Node* cur_right_node = n->right;
    if (n->left && (err = simplify_node(&n->left, t, is_tree_modified)) && err) return err;
    if (n->right && (err = simplify_node(&n->right, t, is_tree_modified)) && err) return err;

    if (cur_left_node && cur_left_node != n->left) *is_tree_modified = true;
    if (cur_right_node && cur_right_node != n->right) *is_tree_modified = true;

    if (n->type != OP_TYPE) return TREE_OK;

    // Теперь приступаем к упрощению текущего узла
    OpType op = n->data.op_data;
    Node* u   = n->left;
    Node* v   = n->right;

    // Свертка констант - если оба ребенка числа, то вычисляем, если унарная операция с числом - вычисляем
    bool simplified_consts = false;
    err                    = simplify_consts(n, node_ptr, t, &simplified_consts);
    if (err || simplified_consts) return err;

    switch (op) {
        case OP_ADD:
            return simplify_add(n, node_ptr, t, &err);

        case OP_MUL:
            return simplify_mul(n, node_ptr, t, &err);

        case OP_SUB:
            return simplify_sub(n, node_ptr, t, &err);

        case OP_DIV:
            // u / 1 -> u
            if (is_one(v)) return replace_with_child(node_ptr, u, t);
            // 0 / v -> 0
            if (is_zero(u) && !(is_zero(v))) return replace_with_num(node_ptr, 0.0, t);
            // u / u -> 1
            if (nodes_equal(u, v)) {
                printf("key of first: %i  key of second: %i\n", u->key, v->key);
                return replace_with_num(node_ptr, 1.0, t);
            }
            // (coeff * base1) / (coeff * base2) -> base1 / base2
            if ((u->type == OP_TYPE && u->data.op_data == OP_MUL) && (v->type == OP_TYPE && v->data.op_data == OP_MUL) && (nodes_equal(u->left, v->left) || nodes_equal(u->left, v->right) || nodes_equal(u->right, v->right) || nodes_equal(u->right, v->left))) {
                Node* base1;
                Node* base2;
                if (nodes_equal(u->left, v->left)) {
                    base1 = u->right;
                    base2 = v->right;
                } else if (nodes_equal(u->left, v->right)) {
                    base1 = u->right;
                    base2 = v->left;
                } else if (nodes_equal(u->right, v->right)) {
                    base1 = u->left;
                    base2 = v->left;
                } else {
                    base1 = u->left;
                    base2 = v->right;
                }

                err = replace_with_child(&((*node_ptr)->left), base1, t);
                if (err) return err;
                err = replace_with_child(&((*node_ptr)->right), base2, t);

                return err;
            }
            // coeff / (coeff * base) -> 1 / base
            if (v->type == OP_TYPE && v->data.op_data == OP_MUL && (nodes_equal(u, v->right) || nodes_equal(u, v->left))) {
                Node* base;

                if (nodes_equal(u, v->right))
                    base = v->left;
                else
                    base = v->right;

                err = replace_with_child(&((*node_ptr)->right), base, t);
                if (err) return err;
                return replace_with_num(&((*node_ptr)->left), 1.0, t);
            }
            // (coeff * base) / coeff -> base
            if (u->type == OP_TYPE && u->data.op_data == OP_MUL && (nodes_equal(u->left, v) || nodes_equal(u->right, v))) {
                Node* base;

                if (nodes_equal(u->left, v))
                    base = u->right;
                else
                    base = u->left;

                return replace_with_child(node_ptr, base, t);
            }

            break;

        case OP_POW:
            // u^1 -> u
            if (is_one(v)) return replace_with_child(node_ptr, u, t);
            // u^0 -> 1
            if (is_zero(v)) return replace_with_num(node_ptr, 1.0, t);
            // 1^v -> 1
            if (is_one(u)) return replace_with_num(node_ptr, 1.0, t);
            // 0^v -> 0
            if (is_zero(u) && !is_zero(v)) return replace_with_num(node_ptr, 0.0, t);
            //
            break;

        default:
            break;
    }

    return TREE_OK;
}

tree_err_t tree_simplify(Tree* t, const char* mode) {
    if (!t || !t->root) return TREE_OK;

    bool number_of_simplifies = true;
    tree_err_t err            = TREE_OK;

    if (mode && !strcmp(mode, "ALL")) {
        int i = 0;
        while (number_of_simplifies && i < MAX_NUMBER_OF_SIMPLIFIES) {
            simplify_node(&t->root, t, &number_of_simplifies);
            i++;
        }
    } else {
        err = simplify_node(&t->root, t, &number_of_simplifies);
    }

    //tree_dump_graph_at("DERIVATIVE", t, __FILE__, __LINE__, "main");
    //system("start chrome http://localhost:8000/logs/html/log.html");

    if (err != TREE_OK) return err;

    // Пересчитываем size после упрощения
    t->size = 0;
    err     = count_nodes(t->root, &t->size);
    if (err) return err;

    tree_renumber(t);

    return TREE_OK;
}