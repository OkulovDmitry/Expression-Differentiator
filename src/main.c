#include "differentiator.h"

int main() {
    tree_log_init();

    Tree t = {0};
    assert_set_hook(tree_dump_hook, &t);  // любой упавший ассерт сбросит дерево в лог
    tree_err_t err = TREE_INIT(&t);
    ASSERT_MSG(err == TREE_OK, tree_strerror(err));

    err = diff_read(&t, "Differentiator_database/first_expr.txt");
    printf("diff_read returned: %d\n", (int)err);
    ASSERT_MSG(err == TREE_OK, tree_strerror(err));

    infix_tree_dump("stdout", &t);
    fprintf(stdout, "\n");

    latex_dump_init("konspekt_kafedry_vyshmata.tex");
    latex_tree_dump("konspekt_kafedry_vyshmata.tex", &t, "Выражение которое нужно упростить: ");

    tree_dump_graph_at("ORIGINAL", &t, __FILE__, __LINE__, "main");

    err = tree_simplify(&t, "ALL");
    printf("tree_simplify after diff read: %d\n", (int)err);
    //ASSERT_MSG(err == TREE_OK, tree_strerror(err));

    err = tree_simplify(&t, "ALL");
    printf("tree_simplify after diff read: %d\n", (int)err);
    //ASSERT_MSG(err == TREE_OK, tree_strerror(err));

    latex_tree_dump("konspekt_kafedry_vyshmata.tex", &t, "Упрощенное выражение - введенное пользователем: ");

    tree_dump_graph_at("ORIGINAL_AFTER_SIMPLIFY", &t, __FILE__, __LINE__, "main");

    Tree t_first_diff = {0};
    err               = TREE_INIT(&t_first_diff);
    ASSERT_MSG(err == TREE_OK, tree_strerror(err));

    assert_set_hook(tree_dump_hook, &t_first_diff);

    err = tree_diff(&t, 0, &t_first_diff);
    printf("tree_diff returned: %d\n", (int)err);
    ASSERT_MSG(err == TREE_OK, tree_strerror(err));

    //system("start chrome http://localhost:8000/logs/html/log.html");

    latex_tree_dump("konspekt_kafedry_vyshmata.tex", &t_first_diff, "Взяли производную, но не упростили:");

    tree_dump_graph_at("AFTER_DIFF", &t_first_diff, __FILE__, __LINE__, "main");

    for (int i = 0; i < 1; i++) {
        err = tree_simplify(&t_first_diff, "ALL");
        printf("tree_simplify after diff returned: %d\n", (int)err);
        ASSERT_MSG(err == TREE_OK, tree_strerror(err));

        tree_dump_graph_at("SIMPLIFED", &t_first_diff, __FILE__, __LINE__, "main");
    }

    printf("i count this tree: %d\n", tree_count_func(&t_first_diff));

    latex_tree_dump("konspekt_kafedry_vyshmata.tex", &t_first_diff, "Упростили производную: ");
    latex_dump_close("konspekt_kafedry_vyshmata.tex");

    tree_dump_graph_at("DERIVATIVE", &t_first_diff, __FILE__, __LINE__, "main");
    printf_nodes_info(t_first_diff.root, t.var_table);

    tree_destroy(&t);
    tree_destroy(&t_first_diff);

    system("start chrome http://localhost:8000/logs/html/log.html");
}