#include <ctype.h>
#include <time.h>

#include "differentiator.h"

int check_bufer(void);
void clear_bufer(void);
tree_err_t database_choose(Tree* t, char* name);
void turn_on(const Tree* t, const char* tex_name, const char* dz_name);
void turn_off(char* tex_name);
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
        "Differentiator in progress. Upon completion, a PDF report detailing \n"
        "step-by-step differentiation and simplification and an HTML page \n"
        "with the ASTs generated at each stage will be produced.\n");
    fflush(stdout);

    turn_on(&t, tex_name, database_name);

    time_t before_diff_start = time(NULL);
    diff_and_eval(&t, tex_name);
    time_t after_diff_end = time(NULL);

    double diff_time = difftime(after_diff_end, before_diff_start);

    if (diff_time < 5)
        _sleep(2);

    turn_off(tex_name);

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
        tree_err_t err = TREE_INIT(t);
        printf("Selection in progress...");
        fflush(stdout);
        ASSERT_MSG(err == TREE_OK, tree_strerror(err));

        err = diff_read(t, name);

        printf("\r\033[2K");
        fflush(stdout);
        printf("read information returned: %d\n", (int)err);
        ASSERT_MSG(err == TREE_OK && t->root != NULL, tree_strerror(err));

        return err;
    }
}

bool tex_name_ok(const char* name) {
    ASSERT_MSG(name != NULL, tree_strerror(NULL_PTR));

    if (!(isalpha((unsigned char)name[0])) && name[0] != '_' && name[0] != '.') return false;
    for (const char* p = name; *p; p++)
        if (!(isalnum((unsigned char)*p)) && *p != '_' && *p != '.') return false;

    return true;
}

//Differentiator_database/diff_info.txt
//konspekt_kafedry_vyshmata.tex

void tex_name_choose(Tree* t, char* name) {
    ASSERT_MSG(t != NULL, tree_strerror(TREE_NULL_PTR));
    ASSERT_MSG(name != NULL, tree_strerror(NULL_PTR));

    scanf("%255s", name);

    if (!tex_name_ok(name)) {
        printf("This input file does not exist.\n");
        printf("Try again: \n");
        clear_bufer();
        tex_name_choose(t, name);
    }
}

void turn_on(const Tree* t, const char* tex_name, const char* dz_name) {
    latex_dump_init(tex_name);
    FILE* tex_file = fopen(tex_name, "a");
    if (!tex_file) return;

    fprintf(tex_file,
            "\\hfill\n"
            "\\begin{claudeattachment}\n"
            "\\href{\\serverurl/%s}{%%\n"
            "  \\mbox{\\sffamily\\scriptsize\\iconfile\\hspace{6pt}\\detokenize{%s} {\\color{claudemuted}\\textperiodcentered\\ 1.4 KB}}%%\n"
            "}\n"
            "\\end{claudeattachment}\\par\n"
            "\\hfill\n"
            "\\begin{claudeusermessage}\n"
            "{\\sffamily Прикрепил файлик с дз по матану очень быстро и кратко реши мне через 2 часа сдать надо}\n"
            "\\end{claudeusermessage}\n"
            "{\\sffamily\\footnotesize\\color{claudemuted}\n"
            "Размышлял 47 минут (свернул $2 \\cdot 0$)\\hspace{5pt}\\claudechevron}\\par\n"
            "\\begin{claudethinking}\n"
            "\\small\\itshape\n"
            "Сворачиваю константу $2 \\cdot 2 - 1 \\to 3$, затем дифференцирую по $x$, после чего упрощаю выражение и подставляю координаты точки.\n"
            "\\end{claudethinking}\n"
            "\\claudelogo[0.9]\\par\n"
            "\\vspace{6pt}\n"
            "Принято, ниже — краткий разбор по шагам без лишней воды.\n",
            dz_name, dz_name);

    fclose(tex_file);
    latex_tree_dump(tex_name, t, "Данные для дифференцирования и подсчета производных функций в точках: ");
}

void turn_off(char* tex_name) {
    FILE* tex_file = fopen(tex_name, "a");
    fprintf(tex_file,
            "\\begin{claudeartifact}\n"
            "\\href{\\serverurl/logs/html/log.html}{%%\n"
            "  \\begin{tabular}{@{}p{\\dimexpr\\linewidth-2pt\\relax}@{}}\n"
            "    {\\sffamily\\footnotesize\\iconfile\\hspace{7pt}\\textbf{AST-дерево} {\\color{claudemuted}\\textperiodcentered\\ HTML}} \\\\[1.5pt]\n"
            "    \\hspace{16pt}{\\scriptsize\\color{claudemuted}Нажмите, чтобы открыть}\n"
            "  \\end{tabular}%%\n"
            "}\n"
            "\\end{claudeartifact}\n"
            "\n"
            "\\vspace{2pt}\n"
            "{\\sffamily\\footnotesize\\color{claudeicon}%%\n"
            "\\iconcopy\\hspace{12pt}%%\n"
            "\\iconthumbup\\hspace{12pt}%%\n"
            "\\iconthumbdown\\hspace{12pt}%%\n"
            "\\href{\\serverurl/retry}{\\mbox{\\iconretry\\hspace{5pt}{\\color{claudeicon}Повторить}}}}\n"
            "\n"
            "\\vfill\n"
            "\n"
            "%% Поле ввода внизу экрана\n"
            "\\begin{claudecomposer}\n"
            "{\\sffamily\\small\\color{claudemuted} Чем я могу помочь вам сегодня?}\\par\n"
            "\\vspace{11pt}\n"
            "\n"
            "{\\sffamily\\footnotesize\\color{claudeicon}\\iconplus\\hspace{10pt}\\iconsliders\\hspace{5pt}{\\color{claudemuted}Инструменты}\\hspace{10pt}\\iconclock\\hspace{4pt}{\\color{claudeaccent}Extended}}\n"
            "\\hfill\n"
            "{\\sffamily\\footnotesize\\color{claudemuted} Sonnet 4.5\\hspace{5pt}\\claudechevron}\\hspace{8pt}\\claudesend\n"
            "\\end{claudecomposer}\n"
            "\\centering\n"
            "{\\sffamily\\scriptsize\\color{claudemuted}\n"
            "ИИ может допускать ошибки. Особенно когда считает $8^3 + 8 - 5$ в уме.}\n"
            "\\end{document}\n");
    fclose(tex_file);
}