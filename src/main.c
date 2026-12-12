#include "differentiator.h"

int check_bufer(void);
void clear_bufer(void);
tree_err_t database_choose(Tree* t, char* name);
void turn_on(const Tree* t, const char* tex_name);
void tex_name_choose(Tree* t, char* name);

int main() {
    printf("Select an input file for Differentiator: \n");
    tree_log_init();

    Tree t = {0};
    assert_set_hook(tree_dump_hook, &t);  // любой упавший ассерт сбросит дерево в лог

    char database_name[256] = "POISON";
    tree_err_t err          = database_choose(&t, database_name);
    ASSERT_MSG(err == TREE_OK, tree_strerror(err));

    tree_dump_graph_at("ORIGINAL", &t, __FILE__, __LINE__, "main");

    printf("Enter the filename for the TeX file with detailed differentiator steps: ");
    fflush(stdout);

    char tex_name[256] = {0};
    tex_name_choose(&t, tex_name);

    printf(
        "Differentiator in progress. Upon completion, a PDF report detailing "
        "step-by-step differentiation and simplification and an HTML page "
        "with the ASTs generated at each stage will be produced.");
    fflush(stdout);

    time_t before_diff_start = time(NULL);
    diff_and_eval(&t, tex_name);
    time_t after_diff_end = time(NULL);

    double diff_time = difftime(after_diff_end, before_diff_start);

    if (diff_time < 5)
        sleep(2);

    printf("\r\033[2K");
    fflush(stdout);

    printf("File generated in %.0f s. AI can make mistakes. Check important info.\n", diff_time);
    fflush(stdout);

    system("start chrome http://localhost:8000/logs/html/log.html");
}

int check_buffer(void) {
    int buffer = getchar();
    if (buffer == '\n' || buffer == EOF) {
        return false;
    }

    return true;
}

void clear_bufer(void) {
    int buffer = 0;
    while ((buffer = getchar()) != '\n' && buffer != EOF);
}

tree_err_t database_choose(Tree* t, char* name) {
    ASSERT_MSG(t != NULL, tree_strerror(TREE_NULL_PTR));
    ASSERT_MSG(name != NULL, tree_strerror(NULL_PTR));

    scanf("%255s", name);
    FILE* database = fopen(name, "r");

    if (!database) {
        printf("This input file does not exist.\n");
        printf("Try again: \n");
        clear_bufer();
        return database_choose(t, name);
    } else {
        fclose(database);
        tree_err_t err = TREE_INIT(&t);
        printf("Selection in progress...");
        fflush(stdout);
        ASSERT_MSG(err == TREE_OK, tree_strerror(err));

        err = diff_read(&t, name);

        printf("\r\033[2K");
        fflush(stdout);
        printf("read information returned: %d\n", (int)err);
        ASSERT_MSG(err == TREE_OK && t->root != NULL, tree_strerror(err));

        return err;
    }
}

bool tex_name_ok(const char* name) {
    ASSERT_MSG(name != NULL, tree_strerror(NULL_PTR));

    if (!(isalpha((unsigned char)name[0])) && name[0] != '_') return false;
    for (const char* p = name; *p; p++)
        if (!(isalnum((unsigned char)*p)) && *p != '_') return false;

    return true;
}

void tex_name_choose(Tree* t, char* name) {
    ASSERT_MSG(t != NULL, tree_strerror(TREE_NULL_PTR));
    ASSERT_MSG(name != NULL, tree_strerror(NULL_PTR));

    scanf("%255s", name);

    if (!tex_name_ok(name)) {
        printf("This input file does not exist.\n");
        printf("Try again: \n");
        clear_bufer();
        return tex_name_choose(t, name);
    }
}

void turn_on(const Tree* t, const char* tex_name) {
    latex_dump_init(tex_name);
    latex_tree_dump(tex_name, &t, "Данные для дифференцирования и подсчета производных функций в точках: ");
}
