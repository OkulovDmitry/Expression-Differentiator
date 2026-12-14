#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <tree_dump.h>

#include "dot_tree_generation.h"
#include "my_assert.h"
#include "tree_defs.h"
#include "tree_ops.h"

int get_priority(const Node* n) {
    return op_info[n->data.op_data].priority;
}

/* ---------- дамп узла в обычный .txt файл --------- */
static void infix_dump_node(FILE* o, const Node* n, int* min_prior, size_t* budget, VarTable* table) {
    if (!n) {
        fputs("nil", o);
        return;
    }

    if (*budget == 0) { /* цикл или битый size */
        fputs("...", o);
        return;
    }

    if (*min_prior < 0) {
        fprintf(o, "\nERROR OF TREE PRINT: WRONG MIN PRIORITY FOR NODE: %i - priority, %i - node\n", *min_prior, n->key);
        return;
    }
    (*budget)--;

    /* листья - переменные и константы*/
    if (n->type == NUM_TYPE || n->type == VAR_TYPE) {
        if (n->type == NUM_TYPE && n->data.num_data < 0 && *min_prior > 0) {
            fputc('(', o);
            print_data(o, n, table);
            fputc(')', o);
        } else {
            print_data(o, n, table);
        }
        return;
    }

    /* унарные функции с приоритетом 4 */
    if (n->type == OP_TYPE && op_info[n->data.op_data].priority == 4) {
        print_data(o, n, table);
        fputc('(', o);
        if (n->right) {
            *min_prior = 0;
            infix_dump_node(o, n->right, min_prior, budget, table);
        } else
            fprintf(o, "nil");
        fputc(')', o);
        return;
    }

    int node_priority = get_priority(n);

    /* бинарные операции */
    bool need_brackets = (node_priority < *min_prior);
    if (need_brackets) fputc('(', o);

    if ((n->data.op_data == OP_SUB || n->data.op_data == OP_ADD) && n->left == NULL) {
        print_data(o, n, table);
        *min_prior = node_priority + 1;
        infix_dump_node(o, n->right, min_prior, budget, table);
    } else {
        int left_prior = (n->data.op_data == OP_POW) ? node_priority + 1 : node_priority;
        infix_dump_node(o, n->left, &left_prior, budget, table);

        print_data(o, n, table);

        int right_prior = (n->data.op_data == OP_SUB || n->data.op_data == OP_POW || n->data.op_data == OP_DIV) ? node_priority + 1 : node_priority;
        infix_dump_node(o, n->right, &right_prior, budget, table);

        if (need_brackets) fputc(')', o);
    }
}

/* -------------------- дамп дерева в .txt ----------------- */
void infix_tree_dump(const char* name, const Tree* t) {
    ASSERT_MSG(name != NULL, tree_strerror(NULL_PTR));
    ASSERT_MSG(t != NULL, tree_strerror(TREE_NULL_PTR));

    FILE* o;
    if (strcmp(name, "stderr") == 0) {
        o = stderr;
    } else if (strcmp(name, "stdout") == 0) {
        o = stdout;
    } else {
        o = fopen(name, "w");
        ASSERT_MSG(o != NULL, tree_strerror(NULL_PTR));
    }

    size_t budget = t->size;
    //fprintf(o, "tree(size = %zu): ", t->size);
    int min_prior = 0;
    infix_dump_node(o, t->root, &min_prior, &budget, t->var_table);
    fputc('\n', o);

    if (o != stderr && o != stdout) fclose(o);
}

/* ---------- дамп узла в формате LaTeX --------- */
static void latex_dump_node(FILE* o, const Node* n, int min_prior, size_t* budget, const VarTable* table) {
    if (!n) {
        fputs("\\text{nil}", o);
        return;
    }

    if (*budget == 0) { /* цикл или битый size */
        fputs("\\dots", o);
        return;
    }

    if (min_prior < 0) {
        fprintf(o, "\n%% ERROR OF TREE PRINT: WRONG MIN PRIORITY FOR NODE: %i - priority, %i - node\n", min_prior, n->key);
        return;
    }
    (*budget)--;

    if (n->type == OP_TYPE && n->data.op_data == OP_SEQ) {
        latex_dump_node(o, n->left, 0, budget, table);
        fputs("\n\\end{dmath*}\n\\begin{dmath*}\n", o);
        latex_dump_node(o, n->right, 0, budget, table);
        return;
    }

    /* листья - переменные и константы */
    if (n->type == NUM_TYPE || n->type == VAR_TYPE) {
        if (n->type == NUM_TYPE && n->data.num_data < 0 && min_prior > 0) {
            fputc('(', o);
            print_tex_data(o, n, table);
            fputc(')', o);
        } else {
            print_tex_data(o, n, table);
        }
        return;
    }

    /* унарные функции с приоритетом 4 */
    if (n->type == OP_TYPE && op_info[n->data.op_data].priority == 4) {
        print_tex_data(o, n, table);
        fputs("\\left(", o);

        if (op_info[n->data.op_data].min_children == 2) {
            if (n->left) {
                latex_dump_node(o, n->left, 0, budget, table);
            } else {
                fputs("\\text{nil}", o);
            }
            fputs(", ", o);
        }

        if (n->right) {
            latex_dump_node(o, n->right, 0, budget, table);
        } else {
            fputs("\\text{nil}", o);
        }
        fputs("\\right)", o);
        return;
    }

    /* деление как \frac{...}{...} */
    if (n->type == OP_TYPE && n->data.op_data == OP_DIV) {
        fputs("\\frac{", o);
        latex_dump_node(o, n->left, 0, budget, table);
        fputs("}{", o);
        latex_dump_node(o, n->right, 0, budget, table);
        fputc('}', o);
        return;
    }

    int node_priority  = get_priority(n);
    bool need_brackets = (node_priority < min_prior);

    if (need_brackets) fputs("\\left(", o);

    if ((n->data.op_data == OP_SUB || n->data.op_data == OP_ADD) && n->left == NULL) {
        /* унарный плюс или минус */
        print_tex_data(o, n, table);
        latex_dump_node(o, n->right, node_priority + 1, budget, table);
    } else if (n->data.op_data == OP_POW) {
        /* возведение в степень основание^{показатель} */
        latex_dump_node(o, n->left, node_priority + 1, budget, table);
        print_tex_data(o, n, table);  // ожидается "^"
        fputc('{', o);
        latex_dump_node(o, n->right, 0, budget, table);
        fputc('}', o);
    } else {
        /* остальные бинарные операции (+, -, *) */
        int left_prior = node_priority;
        latex_dump_node(o, n->left, left_prior, budget, table);

        fputc(' ', o);
        print_tex_data(o, n, table);
        fputc(' ', o);

        int right_prior = (n->data.op_data == OP_SUB) ? node_priority + 1 : node_priority;
        latex_dump_node(o, n->right, right_prior, budget, table);
    }

    if (need_brackets) fputs("\\right)", o);
}

/* -------------------- дамп дерева в .tex ----------------- */
void latex_tree_dump(const char* name, const Tree* t, const char* comment) {
    ASSERT_MSG(name != NULL, tree_strerror(NULL_PTR));
    ASSERT_MSG(t != NULL, tree_strerror(TREE_NULL_PTR));

    FILE* o;
    if (strcmp(name, "stderr") == 0) {
        o = stderr;
    } else if (strcmp(name, "stdout") == 0) {
        o = stdout;
    } else {
        o = fopen(name, "a");
        ASSERT_MSG(o != NULL, tree_strerror(NULL_PTR));
    }

    if (comment != NULL) {
        fprintf(o, "%s\n", comment);
    }

    size_t budget = t->size;
    fputs("\\begin{dmath*}\n", o);
    latex_dump_node(o, t->root, 0, &budget, t->var_table);
    fputs("\n\\end{dmath*}\n\n", o);

    if (o != stderr && o != stdout) fclose(o);
}

void latex_dump_init(const char* name) {
    ASSERT_MSG(name != NULL, tree_strerror(NULL_PTR));

    FILE* o = fopen(name, "w");  // "w" только здесь — очищаем старый отчёт
    ASSERT_MSG(o != NULL, tree_strerror(NULL_PTR));

    fputs(
        "\\documentclass[a4paper,12pt]{article}\n"
        "\\usepackage[utf8]{inputenc}\n"
        "\\usepackage[T2A]{fontenc}\n"
        "\\usepackage[russian]{babel}\n"
        "\\usepackage{amsmath, amssymb}\n"
        "\\usepackage{breqn}\n"
        "\\usepackage[margin=2cm]{geometry}\n"
        "\\usepackage{xcolor}\n"
        "\\usepackage{eso-pic}\n"
        "\\usepackage{tikz}\n"
        "\\usepackage[most]{tcolorbox}\n"
        "\\usepackage[hidelinks]{hyperref}\n"
        "\n"
        "% Базовый адрес локального serve.py\n"
        "\\newcommand{\\serverurl}{http://127.0.0.1:8000}\n"
        "\n"
        "% Палитра тёмной темы Claude\n"
        "\\definecolor{claudebg}{HTML}{262624}\n"
        "\\definecolor{claudefg}{HTML}{E8E6DC}\n"
        "\\definecolor{claudeaccent}{HTML}{D97757}\n"
        "\\definecolor{claudeuser}{HTML}{141413}\n"
        "\\definecolor{claudecard}{HTML}{30302E}\n"
        "\\definecolor{claudeborder}{HTML}{3E3E3A}\n"
        "\\definecolor{claudemuted}{HTML}{9E9B90}\n"
        "\\definecolor{claudeicon}{HTML}{A6A398}\n"
        "\n"
        "\\pagecolor{claudebg}\n"
        "\\color{claudefg}\n"
        "\\pagestyle{empty}\n"
        "\n"
        "\\AddToShipoutPictureBG{%\n"
        "  \\AtPageLowerLeft{%\n"
        "    \\hspace*{-5mm}%\n"
        "    \\raisebox{-5mm}{%\n"
        "      \\textcolor{claudebg}{%\n"
        "        \\rule{\\dimexpr\\paperwidth+10mm\\relax}{\\dimexpr\\paperheight+10mm\\relax}%\n"
        "      }%\n"
        "    }%\n"
        "  }%\n"
        "}\n"
        "\n"
        "% Векторный логотип Claude\n"
        "\\newcommand{\\claudelogo}[1][1]{%\n"
        "  \\tikz[baseline=-0.5ex, scale=#1, line cap=round, claudeaccent]{%\n"
        "    \\foreach \\ang/\\len/\\lw in {\n"
        "      12/0.24/1.15pt, 44/0.19/0.95pt, 74/0.25/1.20pt, 104/0.18/0.90pt,\n"
        "      133/0.24/1.15pt, 166/0.20/1.00pt, 195/0.25/1.15pt, 224/0.18/0.95pt,\n"
        "      254/0.24/1.20pt, 284/0.19/0.95pt, 314/0.25/1.15pt, 344/0.18/0.90pt\n"
        "    }{%\n"
        "      \\draw[line width=\\lw] (\\ang:0.028) -- (\\ang:\\len);\n"
        "    }%\n"
        "    \\fill (0,0) circle (0.042);\n"
        "  }%\n"
        "}\n"
        "\n"
        "% Иконка боковой панели\n"
        "\\newcommand{\\iconsidebar}{%\n"
        "  \\tikz[baseline=-0.4ex, scale=0.82, line cap=round, line join=round, claudeicon]{%\n"
        "    \\draw[line width=0.72pt, rounded corners=1.5pt] (-0.16,-0.12) rectangle (0.16,0.12);\n"
        "    \\draw[line width=0.72pt] (-0.06,-0.12) -- (-0.06,0.12);\n"
        "  }%\n"
        "}\n"
        "\n"
        "% Иконка файла\n"
        "\\newcommand{\\iconfile}{%\n"
        "  \\tikz[baseline=-0.45ex, scale=0.82, line cap=round, line join=round, claudeicon]{%\n"
        "    \\draw[line width=0.72pt, rounded corners=1.1pt]\n"
        "      (-0.11,-0.14) -- (-0.11,0.14) -- (0.04,0.14) -- (0.11,0.07) -- (0.11,-0.14) -- cycle;\n"
        "    \\draw[line width=0.68pt] (0.04,0.14) -- (0.04,0.07) -- (0.11,0.07);\n"
        "    \\draw[line width=0.6pt] (-0.055,-0.02) -- (0.055,-0.02);\n"
        "    \\draw[line width=0.6pt] (-0.055,-0.075) -- (0.03,-0.075);\n"
        "  }%\n"
        "}\n"
        "\n"
        "% Иконка часов\n"
        "\\newcommand{\\iconclock}{%\n"
        "  \\tikz[baseline=-0.4ex, scale=0.78, line cap=round, line join=round, claudeaccent]{%\n"
        "    \\draw[line width=0.72pt] (0,0) circle (0.13);\n"
        "    \\draw[line width=0.72pt] (0,0.075) -- (0,0) -- (0.055,-0.035);\n"
        "  }%\n"
        "}\n"
        "\n"
        "% UI-шеврон вниз\n"
        "\\newcommand{\\claudechevron}{%\n"
        "  \\tikz[baseline=-0.35ex, line cap=round, line join=round, claudeicon]{%\n"
        "    \\draw[line width=0.75pt] (-0.085,0.038) -- (0,-0.042) -- (0.085,0.038);\n"
        "  }%\n"
        "}\n"
        "\n"
        "% Иконка копирования\n"
        "\\newcommand{\\iconcopy}{%\n"
        "  \\tikz[baseline=-0.45ex, scale=0.82, line cap=round, line join=round, claudeicon]{%\n"
        "    \\draw[line width=0.72pt, rounded corners=1.4pt] (-0.05,-0.15) rectangle (0.16,0.09);\n"
        "    \\draw[line width=0.72pt, rounded corners=1.4pt]\n"
        "      (-0.08,-0.06) -- (-0.15,-0.06) -- (-0.15,0.17) -- (0.07,0.17) -- (0.07,0.12);\n"
        "  }%\n"
        "}\n"
        "\n"
        "% Иконка \"нравится\"\n"
        "\\newcommand{\\iconthumbup}{%\n"
        "  \\tikz[baseline=-0.45ex, scale=0.82, line cap=round, line join=round, claudeicon]{%\n"
        "    \\draw[line width=0.72pt, rounded corners=0.9pt] (-0.17,-0.13) rectangle (-0.08,0.03);\n"
        "    \\draw[line width=0.72pt, rounded corners=1.2pt]\n"
        "      (-0.08,0.02) -- (-0.01,0.15) -- (0.04,0.15) -- (0.03,0.04) -- (0.15,0.04) -- (0.13,-0.13) -- (-0.08,-0.13);\n"
        "  }%\n"
        "}\n"
        "\n"
        "% Иконка \"не нравится\"\n"
        "\\newcommand{\\iconthumbdown}{%\n"
        "  \\tikz[baseline=-0.45ex, scale=0.82, yscale=-1, line cap=round, line join=round, claudeicon]{%\n"
        "    \\draw[line width=0.72pt, rounded corners=0.9pt] (-0.17,-0.13) rectangle (-0.08,0.03);\n"
        "    \\draw[line width=0.72pt, rounded corners=1.2pt]\n"
        "      (-0.08,0.02) -- (-0.01,0.15) -- (0.04,0.15) -- (0.03,0.04) -- (0.15,0.04) -- (0.13,-0.13) -- (-0.08,-0.13);\n"
        "  }%\n"
        "}\n"
        "\n"
        "% Иконка \"Повторить\"\n"
        "\\newcommand{\\iconretry}{%\n"
        "  \\tikz[baseline=-0.45ex, scale=0.82, line cap=round, line join=round, claudeicon]{%\n"
        "    \\draw[line width=0.72pt] (55:0.145) arc (55:345:0.145);\n"
        "    \\draw[line width=0.72pt] (0.085,0.195) -- (0.082,0.115) -- (0.162,0.118);\n"
        "  }%\n"
        "}\n"
        "\n"
        "% Иконка \"+\"\n"
        "\\newcommand{\\iconplus}{%\n"
        "  \\tikz[baseline=-0.4ex, scale=0.82, line cap=round, claudeicon]{%\n"
        "    \\draw[line width=0.78pt] (-0.12,0) -- (0.12,0) (0,-0.12) -- (0,0.12);\n"
        "  }%\n"
        "}\n"
        "\n"
        "% Иконка ползунков\n"
        "\\newcommand{\\iconsliders}{%\n"
        "  \\tikz[baseline=-0.4ex, scale=0.82, line cap=round, claudeicon]{%\n"
        "    \\draw[line width=0.72pt] (-0.14,0.065) -- (0.14,0.065);\n"
        "    \\draw[line width=0.72pt] (-0.14,-0.065) -- (0.14,-0.065);\n"
        "    \\fill[claudecard] (-0.045,0.065) circle (0.042);\n"
        "    \\draw[line width=0.72pt] (-0.045,0.065) circle (0.042);\n"
        "    \\fill[claudecard] (0.055,-0.065) circle (0.042);\n"
        "    \\draw[line width=0.72pt] (0.055,-0.065) circle (0.042);\n"
        "  }%\n"
        "}\n"
        "\n"
        "% Кликабельная кнопка отправки с фиксированной областью нажатия\n"
        "\\newcommand{\\claudesend}[1][\\serverurl/tokens_over.html]{%\n"
        "  \\href{#1}{%\n"
        "    \\mbox{%\n"
        "      \\tikz[baseline=-0.55ex]{%\n"
        "        \\path[use as bounding box] (-0.28,-0.28) rectangle (0.28,0.28);\n"
        "        \\fill[claudeaccent, rounded corners=5.5pt] (-0.28,-0.28) rectangle (0.28,0.28);\n"
        "        \\draw[claudefg, line width=1.45pt, line cap=round, line join=round]\n"
        "          (0,-0.115) -- (0,0.115) (-0.095,0.025) -- (0,0.12) -- (0.095,0.025);\n"
        "      }%\n"
        "    }%\n"
        "  }%\n"
        "}\n"
        "\n"
        "% Чип прикреплённого файла над запросом пользователя\n"
        "\\newtcolorbox{claudeattachment}{\n"
        "  enhanced,\n"
        "  hbox,\n"
        "  colback=claudecard,\n"
        "  colframe=claudeborder,\n"
        "  coltext=claudefg,\n"
        "  boxrule=0.45pt,\n"
        "  arc=7pt,\n"
        "  left=8pt,\n"
        "  right=9pt,\n"
        "  top=4.5pt,\n"
        "  bottom=4.5pt,\n"
        "  before skip=2pt,\n"
        "  after skip=5pt\n"
        "}\n"
        "\n"
        "% Пузырь сообщения пользователя\n"
        "\\newtcolorbox{claudeusermessage}{\n"
        "  enhanced,\n"
        "  colback=claudeuser,\n"
        "  colframe=claudeborder,\n"
        "  coltext=claudefg,\n"
        "  boxrule=0.45pt,\n"
        "  arc=11pt,\n"
        "  left=13pt,\n"
        "  right=13pt,\n"
        "  top=10pt,\n"
        "  bottom=10pt,\n"
        "  width=0.74\\textwidth,\n"
        "  before skip=0pt,\n"
        "  after skip=16pt\n"
        "}\n"
        "\n"
        "% Блок размышлений\n"
        "\\newtcolorbox{claudethinking}{\n"
        "  enhanced,\n"
        "  breakable,\n"
        "  frame hidden,\n"
        "  colback=claudebg,\n"
        "  coltext=claudemuted,\n"
        "  borderline west={1.3pt}{0pt}{claudeborder},\n"
        "  left=10pt,\n"
        "  right=4pt,\n"
        "  top=2pt,\n"
        "  bottom=2pt,\n"
        "  before skip=5pt,\n"
        "  after skip=13pt\n"
        "}\n"
        "\n"
        "% Карточка-артефакт в конце ответа\n"
        "\\newtcolorbox{claudeartifact}{\n"
        "  enhanced,\n"
        "  colback=claudecard,\n"
        "  colframe=claudeborder,\n"
        "  coltext=claudefg,\n"
        "  boxrule=0.5pt,\n"
        "  arc=9pt,\n"
        "  left=11pt,\n"
        "  right=11pt,\n"
        "  top=8pt,\n"
        "  bottom=8pt,\n"
        "  width=0.62\\textwidth,\n"
        "  before skip=10pt,\n"
        "  after skip=10pt\n"
        "}\n"
        "\n"
        "% Имитация нижней панели ввода\n"
        "\\newtcolorbox{claudecomposer}{\n"
        "  enhanced,\n"
        "  colback=claudecard,\n"
        "  colframe=claudeborder,\n"
        "  boxrule=0.55pt,\n"
        "  arc=13pt,\n"
        "  left=13pt,\n"
        "  right=10pt,\n"
        "  top=10pt,\n"
        "  bottom=8pt,\n"
        "  before skip=12pt,\n"
        "  after skip=6pt\n"
        "}\n"
        "\n"
        "\\begin{document}\n"
        "\n"
        "% Верхняя полоса чата\n"
        "{\\sffamily\\small\\color{claudemuted}%\n"
        "\\iconsidebar\\hspace{9pt}%\n"
        "Символьный разбор и упрощение AST\\hspace{5pt}\\claudechevron}\\hfill\n"
        "{\\sffamily\\scriptsize\\color{claudemuted}Поделиться}\\hspace{9pt}\\claudelogo[0.75]\\par\n"
        "\\vspace{5pt}\n"
        "{\\color{claudeborder}\\hrule height 0.4pt}\n"
        "\\vspace{14pt}\n",
        o);

    fclose(o);
}

void latex_dump_close(const char* name) {
    ASSERT_MSG(name != NULL, tree_strerror(NULL_PTR));

    FILE* o = fopen(name, "a");
    ASSERT_MSG(o != NULL, tree_strerror(NULL_PTR));

    fputs("\\end{document}\n", o);
    fclose(o);
}

/* ----------------------- заменяет спец. символы html на безопасные текстовые коды - html-сущности ------------------------*/
static void html_escape(FILE* o, const char* s) {
    for (; *s; s++) {
        switch (*s) {
            case '&':
                fputs("&amp;", o);
                break;
            case '<':
                fputs("&lt;", o);
                break;
            case '>':
                fputs("&gt;", o);
                break;
            default:
                fputc(*s, o);
        }
    }
}

/* ------------------------ выбор функции дампа при падении assert -------------------- */
void tree_dump_hook(const char* name, void* ctx) {
    tree_dump_graph(name, (const Tree*)ctx);
}

/* ---------------------------------------- дамп дерева в html с записью позиции где произошел вызов -------------------------------------*/
tree_err_t tree_dump_graph_at(const char* base_name, const Tree* tree,
                              const char* call_file, int call_line, const char* call_func) {
    if (tree == NULL || base_name == NULL) return TREE_NULL_PTR;

    char dot[256], svg[256];
    char dot_comm[256], svg_comm[256];
    snprintf(dot, sizeof(dot), "../dot/%s_ortho.dot", base_name);
    snprintf(svg, sizeof(svg), "../svg/%s_ortho.svg", base_name);
    snprintf(dot_comm, sizeof(dot_comm), "./logs/dot/%s_ortho.dot", base_name);
    snprintf(svg_comm, sizeof(svg_comm), "./logs/svg/%s_ortho.svg", base_name);
    tree_err_t err;

    static int dump_id = 0;
    dump_id++;

    FILE* out = fopen(dot_comm, "w");
    if (out == NULL) return TREE_IO_ERROR;

    FILE* log_file = fopen("logs/html/log.html", "a");
    if (log_file == NULL) {
        fclose(out);
        return TREE_IO_ERROR;
    }

    const char* mode_str = TREE_GV_MODE;
    fprintf(log_file, "<div class=\"dump-card\">\n");
    fprintf(log_file,
            "  <div class=\"meta\">Dump called from <span class=\"meta-func\">%s()</span> "
            "at <span class=\"meta-file\">%s:%d</span></div>\n",
            call_func, call_file, call_line);
#ifdef TREE_DEBUG
    fprintf(log_file,
            "  <div class=\"meta\">Tree <span class=\"meta-func\">%s</span> created in "
            "<span class=\"meta-func\">%s()</span> at <span class=\"meta-file\">%s:%d</span></div>\n",
            tree->name ? tree->name : "?",
            tree->function ? tree->function : "?",
            tree->file ? tree->file : "?",
            tree->line);
#endif  // печать места создания дерева

    const char* fail_file;
    const char* fail_func;
    const char* fail_expr;
    int fail_line;
    if (assert_get_place(&fail_file, &fail_line, &fail_func, &fail_expr)) {
        fprintf(log_file, "  <div class=\"error\"><b>ASSERT FAILED</b> at %s:%d in %s()<br>condition: <code>",
                fail_file, fail_line, fail_func);
        html_escape(log_file, fail_expr);
        fprintf(log_file, "</code></div>\n");
    }  // печать места падения

    fprintf(log_file, "  <div class=\"meta\"><strong>DUMP #%d</strong> | Mode: <span class=\"meta-func\">%s</span> | File: <span class=\"meta-file\">%s</span></div>\n",
            dump_id, mode_str, svg_comm);
    fprintf(log_file, "  <table class=\"stats-table\">\n");
    if (tree->root != NULL) {
        fprintf(log_file,
                "    <tr>"
                "<td class=\"var-name\">Size:</td><td class=\"var-val\">%zu</td>"
                "<td class=\"var-name\">Key of root:</td><td class=\"var-val\">%d</td>"
                "<td class=\"var-name\">Data of root:</td><td class=\"var-val\">",
                tree->size, tree->root->key);
        print_data(log_file, tree->root, tree->var_table);
        fprintf(log_file, "</td>");
        if (tree->root->left != NULL) {
            fprintf(log_file,
                    "<td class=\"var-name\">Key of left child:</td><td class=\"var-val\">%d</td>", tree->root->left->key);
        }
        if (tree->root->right != NULL) {
            fprintf(log_file,
                    "<td class=\"var-name\">Key of right child:</td><td class=\"var-val\">%d</td>", tree->root->right->key);
        }
    } else {
        fprintf(log_file, "    <tr><td class=\"var-name\">Size:</td><td class=\"var-val\">0 (Empty tree)</td>\n");
    }
    fprintf(log_file, "</tr>\n");
    fprintf(log_file, "  </table>\n");

    // ============================ заголовок =========================
    fprintf(out, "digraph tree {\n");
    const char* splines = (strcmp(TREE_GV_MODE, "ORTHO") == 0) ? "ortho" : "true";
    double nodesep      = (strcmp(TREE_GV_MODE, "ORTHO") == 0) ? 2.0 : 1.6;
    double ranksep      = (strcmp(TREE_GV_MODE, "ORTHO") == 0) ? 2.5 : 1.5;
    fprintf(out, "  graph [dpi=110, bgcolor=\"" GV_BG
                 "\", splines=%s, pad=0.5,"
                 " nodesep=%.1f, ranksep=%.1f];\n",
            splines, nodesep, ranksep);
    fprintf(out, "  node  [shape=rectangle, style=\"rounded,filled\", fontcolor=\"" GV_TEXT
                 "\","
                 " fontsize=30, width=6.2, height=2.5, penwidth=3];\n");
    fprintf(out, "  edge  [penwidth=2, arrowsize=1.0];\n");

    //==================================================================================

    // ============================== ячейки ==========================
    int qur_num = 0;
    err         = node_dump_graph(tree, tree->root, &qur_num, out);
    ASSERT(err == TREE_OK);

    // =========================== стрелки ============================
    qur_num = 0;
    err     = arrow_dump_graph(tree->root, &qur_num, out);
    ASSERT(err == TREE_OK);

    // =========== все ячейки строятся сверху вниз ================
    fprintf(out, "  { rank=TB;");
    for (size_t i = 0; i < tree->size; i++) fprintf(out, " cell%zu;", i);
    fprintf(out, " }\n");

    fprintf(out, "}\n");
    fclose(out);

    // ================================ запуск dot ===================================
    char cmd[1024] = {0};
    snprintf(cmd, sizeof(cmd), "dot -Tsvg \"%s\" -o \"%s\"", dot_comm, svg_comm);
    if (system(cmd) != 0) {
        fprintf(log_file, "  <div style=\"color: #e06c75; font-weight: bold;\">[ERROR] Graphviz generation failed!</div>\n");
        fprintf(log_file, "</div>\n");  // Закрываем dump-card
        fclose(log_file);
        return TREE_DOT_CANT_OPEN;
    }

    fprintf(log_file, "  <div class=\"graph-container\">\n");
    fprintf(log_file, "    <img src=\"%s\" alt=\"List State\">\n", svg);
    fprintf(log_file, "  </div>\n");
    fprintf(log_file, "</div>\n");  // Закрываем dump-card

    fclose(log_file);

    return TREE_OK;
}

/* -------------------------- генерация заголовка html файла ------------------------------*/
void tree_log_init() {
    FILE* log = fopen("logs/html/log.html", "w");
    if (!log) return;

    /* 1 строка - говорит браузеру чт осейчас будет современный HTML5 и его нужно читать по актуальным правилам
       meta - это для текста на русском
       4 строка - задает текст, который будет написан на самой вкладке в браузере рядом с иконкой
       далее в стайле задается правила внешнего вида для тегов:
           выбираем тег боди и пишем условия: цвета окружения текста отступы и прочее
           далее следующий тег - натсройка внешнего вида главного заголовка страницы и самой карточки дампа
           и следующий тег - натсройка дампа самой картинки
           и далее настройка текста внутри карточки  - где и почему вызван дамп, таблички с переменными окраска и прочее
           и завершающий блок - чтобы картинка не ломала верстку и читалась на темном фоне
       */

    fprintf(log,
            "<!DOCTYPE html>\n"
            "<html>\n<head>\n"
            " <meta charset=\"UTF-8\">\n"
            " <title>Tree Lifecycle Log</title>\n"
            "<style>\n"
            "   body {\n"
            "       font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif;\n"
            "       background-color: #13161A;\n"
            "       color: #C9D1D9;\n"
            "       padding: 30px;\n"
            "       margin: 0;\n"
            "   }\n"
            "   h1 {\n"
            "       color: #F0F6FC;\n"
            "       border-bottom: 2px solid #30363D;\n"
            "       padding-bottom: 10px;\n"
            "   }\n"
            "   .dump-card {\n"
            "       background-color: #1E232A;\n"
            "       border: 1px solid #30363D;\n"
            "       border-left: 5px solid #58A6FF;\n"
            "       border-radius: 6px;\n"
            "       padding: 20px;\n"
            "       margin-bottom: 25px;\n"
            "       box-shadow: 0 4px 6px rgba(0,0,0,0.3);\n"
            "   }\n"
            "   .meta {\n"
            "       font-size: 0.95em;\n"
            "       color: #85c1e9;\n"
            "       margin-bottom: 10px;\n"
            "   }\n"
            "   .meta-func { color: #dcdcaa; font-weight: bold; }\n"
            "   .meta-file { color: #ce9178; }\n"
            "   .stats-table {\n"
            "       border-collapse: collapse;\n"
            "       margin: 10px;\n"
            "   }\n"
            "   .stats-table td {\n"
            "       padding: 4px 15px 4px 0;\n"
            "   }\n"
            "   .var-name { color: #9cdcfe; font-weight: bold; }\n"
            "   .var-val { color: #b5cea8; }\n"
            " .graph-container {\n"
            "   position: relative;\n"
            "   background-color: #1B1F24;\n"
            "   border: 1px solid #30363D;\n"
            "   border-radius: 4px;\n"
            "   margin-top: 15px;\n"
            "   width: 100%%;\n"
            "   height: 75vh;\n"
            "   overflow: hidden;\n"
            "   cursor: grab;\n"
            " }\n"
            "    img {\n"
            "        max-width: 100%%;\n"
            "        max-height: 85vh;\n"
            "        height: auto;\n"
            "    }\n"
            "    img.zoomed {\n"
            "        max-width: none;\n"
            "        max-height: none;\n"
            "        cursor: zoom-out;\n"
            "    }\n"
            "       /* темный скроллбар */\n"
            "       ::-webkit-scrollbar {\n"
            "           width: 10px;\n"
            "           height: 10px;\n"
            "       }\n"
            "       ::-webkit-scrollbar-track {\n"
            "           background: #16191E;\n"
            "           border-radius: 4px;\n"
            "       }\n"
            "       ::-webkit-scrollbar-thumb {\n"
            "           background: #38414D;\n"
            "           border-radius: 4px;\n"
            "       }\n"
            "       ::-webkit-scrollbar-thumb:hover {\n"
            "           background: #555555;\n"
            "    }\n"
            "    .error {\n"
            "        background-color: #3a1d1d;\n"
            "        border-left: 5px solid #f85149;\n"
            "        color: #ffb4ae;\n"
            "        padding: 10px 15px;\n"
            "        margin: 15px 0;\n"
            "        border-radius: 4px;\n"
            "   }\n"
            "</style>\n"
            "<script>\n"
            "document.addEventListener('DOMContentLoaded', () => {\n"
            "  document.querySelectorAll('.graph-container').forEach(container => {\n"
            "    const img = container.querySelector('img');\n"
            "    if (!img) return;\n"
            "    const hint = document.createElement('div');\n"
            "    hint.className = 'zoom-hint';\n"
            "    hint.textContent = 'Щипок / Ctrl+колесо: зум | Свайп 2 пальцами / ЛКМ: двигать | Двойной клик: сброс';\n"
            "    container.appendChild(hint);\n"
            "\n"
            "    let scale = 1, panX = 0, panY = 0;\n"
            "    let isDragging = false, startX = 0, startY = 0;\n"
            "\n"
            "    const update = () => {\n"
            "      img.style.transform = `translate(${panX}px, ${panY}px) scale(${scale})`;\n"
            "    };\n"
            "\n"
            "    container.addEventListener('wheel', e => {\n"
            "      e.preventDefault();\n"
            "      if (e.ctrlKey) {\n"
            "        const rect = container.getBoundingClientRect();\n"
            "        const xs = (e.clientX - rect.left - panX) / scale;\n"
            "        const ys = (e.clientY - rect.top - panY) / scale;\n"
            "        const clampedDelta = Math.max(-25, Math.min(25, e.deltaY));\n"
            "        const zoomFactor = Math.exp(-clampedDelta * 0.003);\n"
            "        const newScale = Math.min(Math.max(0.2, scale * zoomFactor), 10);\n"
            "        panX = e.clientX - rect.left - xs * newScale;\n"
            "        panY = e.clientY - rect.top - ys * newScale;\n"
            "        scale = newScale;\n"
            "      } else {\n"
            "        panX -= e.deltaX;\n"
            "        panY -= e.deltaY;\n"
            "      }\n"
            "      update();\n"
            "    }, { passive: false });\n"
            "\n"
            "    container.addEventListener('mousedown', e => {\n"
            "      if (e.button !== 0) return;\n"
            "      isDragging = true;\n"
            "      startX = e.clientX - panX;\n"
            "      startY = e.clientY - panY;\n"
            "    });\n"
            "\n"
            "    window.addEventListener('mousemove', e => {\n"
            "      if (!isDragging) return;\n"
            "      panX = e.clientX - startX;\n"
            "      panY = e.clientY - startY;\n"
            "      update();\n"
            "    });\n"
            "\n"
            "    window.addEventListener('mouseup', () => { isDragging = false; });\n"
            "\n"
            "    container.addEventListener('dblclick', () => {\n"
            "      scale = 1; panX = 0; panY = 0;\n"
            "      update();\n"
            "    });\n"
            "  });\n"
            "});\n"
            "</script>\n"
            "</head>\n<body>\n<h1>Tree Execution History</h1>\n");
    fclose(log);
}

const char* get_random_diff_phrase(void) {
    const char* diff_phrases[] = {
        "Отлично! Сейчас я беру производную от этого выражения...",
        "Хороший шаг, приступаю к дифференцированию текущего узла...",
        "Давайте я аккуратно продифференцирую данное поддерево...",
        "Понял задачу, вычисляю производную для этого фрагмента...",
        "Секунду, сейчас нахожу производную по заданной переменной...",
        "Продолжаю работу и выполняю дифференцирование этого выражения...",
        "Так, здесь нужно взять производную — уже делаю...",
        "Применяю дифференцирование к текущему узлу дерева...",
        "Хорошо, прямо сейчас рассчитываю производную этой части...",
        "Идем дальше, беру производную от выбранного поддерева..."};
    size_t count = sizeof(diff_phrases) / sizeof(diff_phrases[0]);
    return diff_phrases[rand() % count];
}

const char* get_random_simp_phrase(void) {
    const char* simp_phrases[] = {
        "Отлично! Сейчас я упрощаю это выражение...",
        "Хороший шаг, приступаю к упрощению текущего узла...",
        "Давайте я аккуратно упрощу данное поддерево...",
        "Понял задачу, выполняю упрощение этого фрагмента...",
        "Секунду, сейчас привожу это выражение к более простому виду...",
        "Продолжаю работу и упрощаю текущую часть дерева...",
        "Так, здесь нужно упростить выражение — уже делаю...",
        "Применяю упрощение к текущему узлу дерева...",
        "Хорошо, прямо сейчас сокращаю и упрощаю эту часть...",
        "Идем дальше, упрощаю выбранное поддерево..."};
    size_t count = sizeof(simp_phrases) / sizeof(simp_phrases[0]);
    return simp_phrases[rand() % count];
}

const char* get_random_eval_phrase(void) {
    const char* eval_phrases[] = {
        "Отлично! Сейчас я вычисляю численное значение этого выражения...",
        "Хороший шаг, приступаю к подсчету текущего узла...",
        "Давайте я аккуратно посчитаю значение данного поддерева...",
        "Понял задачу, выполняю численный подсчет этого фрагмента...",
        "Секунду, сейчас считаю числовое значение этой части...",
        "Продолжаю работу и вычисляю значение текущего узла дерева...",
        "Так, здесь нужно посчитать выражение — уже делаю...",
        "Выполняю подсчет значения для текущего узла дерева...",
        "Хорошо, прямо сейчас нахожу численный результат этой части...",
        "Идем дальше, вычисляю значение выбранного поддерева..."};

    size_t count = sizeof(eval_phrases) / sizeof(eval_phrases[0]);
    return eval_phrases[rand() % count];
}

void fail_generation(const char* dump_name, Tree* t, const char* func_name) {
    if (!strcmp(dump_name, "stdout")) {
        printf("Something went wrong while generating the response. Please try again later.");
        fflush(stdout);
        tree_dump_graph_at("ERROR", t, __FILE__, __LINE__, func_name);
        _Exit(1);
    } else {
        FILE* dump_file = fopen(dump_name, "a");
        fprintf(dump_file, "Something went wrong while generating the response. Please try again later.");
        fflush(dump_file);
        fclose(dump_file);
        tree_dump_graph_at("ERROR", t, __FILE__, __LINE__, func_name);
        _Exit(1);
    }
}