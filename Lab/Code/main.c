#include <stdio.h>
#include <string.h>

#include "intercode.h"
#include "semantic.h"
#include "tree.h"

extern FILE* yyin;
extern int yyparse(void);
extern void yyrestart(FILE*);
extern int yylineno;
extern int yynerrs;   // 语法错误的数量
extern int lexnerrs;  // 词法错误的数量

struct TreeNode* root = NULL;

int main(int argc, char** argv)
{
    int ast_mode = FALSE;
    const char* input_path = NULL;
    const char* output_path = NULL;

    if (argc < 2) {
        fprintf(stderr, "Usage: %s [--ast] <input.cmm> [output.ir|-]\n", argv[0]);
        return 1;
    }

    if (strcmp(argv[1], "--ast") == 0) {
        if (argc < 3) {
            fprintf(stderr, "Usage: %s --ast <input.cmm>\n", argv[0]);
            return 1;
        }
        ast_mode = TRUE;
        input_path = argv[2];
    } else {
        input_path = argv[1];
        if (argc >= 3) {
            output_path = argv[2];
        }
    }

    FILE* fin = fopen(input_path, "r");
    if (!fin) {
        perror(input_path);
        return 1;
    }

    yyrestart(fin);
    yylineno = 1;
    yyparse();
    fclose(fin);

    if ((lexnerrs != 0) || (yynerrs != 0)) {
        FreeAllNodes();
        return 1;
    }

    if (ast_mode) {
        PrintTree(root, 0);
        FreeAllNodes();
        return 0;
    }

    int sem_errs = analyseSemantic(root);
    if (sem_errs != 0) {
        FreeAllNodes();
        return 1;
    }

    if (output_path != NULL) {
        FILE* fout = (strcmp(output_path, "-") == 0) ? stdout : fopen(output_path, "w");
        if (!fout) {
            perror(output_path);
            FreeAllNodes();
            return 1;
        }
        printInterCode(fout);
        if (fout != stdout) {
            fclose(fout);
        }
    }

    FreeAllNodes();
    return 0;
}
