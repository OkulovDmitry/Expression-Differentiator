#include "tree_ops.h"

#include "my_assert.h"
#include "tree_core.h"
#include "tree_defs.h"
#include "tree_errors.h"

const OpInfo op_info[NUMBER_OF_OPERATIONS] = {
    {.operation_ord = "+", .operation_tex = "+", .priority = 1, .min_children = 1, .max_children = 2},
    {.operation_ord = "-", .operation_tex = "-", .priority = 1, .min_children = 1, .max_children = 2},
    {.operation_ord = "*", .operation_tex = "\\cdot", .priority = 2, .min_children = 2, .max_children = 2},
    {.operation_ord = "/", .operation_tex = "/", .priority = 2, .min_children = 2, .max_children = 2},
    {.operation_ord = "sin", .operation_tex = "\\sin", .priority = 4, .min_children = 1, .max_children = 1},
    {.operation_ord = "cos", .operation_tex = "\\cos", .priority = 4, .min_children = 1, .max_children = 1},
    {.operation_ord = "ln", .operation_tex = "\\ln", .priority = 4, .min_children = 1, .max_children = 1},
    {.operation_ord = "^", .operation_tex = "^", .priority = 3, .min_children = 2, .max_children = 2},
    {.operation_ord = "=", .operation_tex = "=", .priority = 1, .min_children = 2, .max_children = 2},
    {.operation_ord = ";", .operation_tex = ";", .priority = 0, .min_children = 1, .max_children = 2},
    {.operation_ord = "diff", .operation_tex = "diff", .priority = 4, .min_children = 2, .max_children = 2},
};

const ConstInfo consts_info[NUMBER_OF_CONSTS] = {
    {.const_tex_name = "\pi", .const_name = "pi", .const_data = 3.14},
    {.const_tex_name = "e", .const_name = "e", .const_data = 2.73},
    {.const_tex_name = "g", .const_name = "g", .const_data = 9.81},
    {.const_tex_name = "\alpha", .const_name = "alpha", .const_data = VAR_POISON},
    {.const_tex_name = "\beta", .const_name = "beta", .const_data = VAR_POISON},
    {.const_tex_name = "\gamma", .const_name = "gamma", .const_data = VAR_POISON},
    {.const_tex_name = "\delta", .const_name = "delta", .const_data = VAR_POISON},
    {.const_tex_name = "\epsilon", .const_name = "epsilon", .const_data = VAR_POISON},
    {.const_tex_name = "\zeta", .const_name = "zeta", .const_data = VAR_POISON},
};

static void renumber_node(Node* n, int* counter) {
    if (!n) return;
    renumber_node(n->left, counter);
    n->key = (*counter)++;
    renumber_node(n->right, counter);
}

void tree_renumber(Tree* t) {
    ASSERT(t != NULL);
    int counter = 0;
    renumber_node(t->root, &counter);
}

/* заменяет поддерево u поддеревом v */
void transplant(Tree* t, Node* u, Node* v) {
    if (!u->head)
        t->root = v; /* u был корнем дерева */
    else if (u == u->head->left)
        u->head->left = v;
    else
        u->head->right = v;

    if (v) v->head = u->head;
}

/* ----- используется для печати узла типа union ------ */
void print_data(FILE* o, const Node* n, const VarTable* table) {
    switch (n->type) {
        case INT_TYPE:
            fprintf(o, "%d", n->data.int_data);
            break;
        case DOUBLE_TYPE:
            fprintf(o, "%lf", n->data.double_data);
            break;
        case STRING_TYPE:
            fprintf(o, "%s", n->data.string_data ? n->data.string_data : "(null)");
            break;
        case CHAR_TYPE:
            fprintf(o, "%c", n->data.char_data);
            break;
        case NUM_TYPE:
            fprintf(o, "%g", n->data.num_data);
            break;
        case VAR_TYPE:
            fprintf(o, "%s", (table && n->data.var_data < table->size) ? table->vars[n->data.var_data].name : "(null)");
            break;
        case OP_TYPE:
            fprintf(o, "%s", op_info[n->data.op_data].operation_ord);
            break;
        default:
            fprintf(o, "POISON");
            break;
    }
}

/* ---- для вывода значения узла в формате TeX ---- */
void print_tex_data(FILE* o, const Node* n, const VarTable* table) {
    if (n->type == NUM_TYPE) {
        fprintf(o, "%g", n->data.num_data);
    } else if (n->type == VAR_TYPE) {
        fprintf(o, "%s", table->vars[n->data.var_data].name);
    } else if (n->type == OP_TYPE) {
        fputs(op_info[n->data.op_data].operation_tex, o);
    }
}

tree_err_t tree_load_to_bufer(Tree* t, const char* file_name) {
    if (!t || !file_name) return TREE_NULL_PTR;

    FILE* in = fopen(file_name, "rb");
    if (!in) return ERROR_NULL_FILE;

    if (fseek(in, 0, SEEK_END) != 0) {
        fclose(in);
        return TREE_IO_ERROR;
    }
    long sz = ftell(in);
    if (sz < 0) {
        fclose(in);
        return TREE_IO_ERROR;
    }
    rewind(in);
    if (sz == 0) {
        fclose(in);
        return ERROR_NULL_FILE;
    }
    if ((size_t)sz + 1 > TREE_MAX_BUF_CAP) {
        fclose(in);
        return TREE_BUFER_CORRYPTED;
    }

    tree_destroy(t);
    tree_err_t err = TREE_INIT(t);
    if (err != TREE_OK) {
        fclose(in);
        return err;
    }

    while ((size_t)sz + 1 > t->buf_cap) {
        err = resize_up(t);
        if (err != TREE_OK) {
            fclose(in);
            return err;
        }
    }  // создаем буфер под файл

    size_t got = fread(t->bufer, 1, (size_t)sz, in);
    fclose(in);  // принимаем буфер

    t->buf_used = got;
    memset(t->bufer + got, 0, t->buf_cap - got);  // обнуляем хвост буфера
}