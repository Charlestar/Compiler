%{
	#include "tree.h"
	#include "lex.yy.c"
	#include <stdio.h>

	void yyerror(const char *);
	extern struct TreeNode* root;
	extern int errline;
	static int start_line = 0;
%}

%locations
%define parse.error verbose

/* declared types */
%union {
	int type_int;
	float type_float;
	struct TreeNode* type_node;
}

/* declared tokens */

%token <type_node> ID
%token <type_node> INT
%token <type_node> FLOAT
%token <type_node> STRUCT
%token <type_node> RETURN
%token <type_node> IF
%token <type_node> ELSE
%token <type_node> WHILE

%token <type_node> RELOP
%token <type_node> TYPE

%token <type_node> SEMI     ";"
%token <type_node> COMMA    ","
%token <type_node> ASSIGNOP "="
%token <type_node> PLUS     "+"
%token <type_node> SUB      "-"
%token <type_node> STAR     "*"
%token <type_node> DIV      "/"
%token <type_node> AND      "&&"
%token <type_node> OR       "||"
%token <type_node> DOT      "."
%token <type_node> NOT      "!"
%token <type_node> LP       "("
%token <type_node> RP       ")"
%token <type_node> LB       "["
%token <type_node> RB       "]"
%token <type_node> LC       "{"
%token <type_node> RC       "}"

%nonassoc REDUCE_ERROR
%nonassoc error
%nonassoc LOWER_THAN_ELSE
%nonassoc ELSE

%right "="
%left "||"
%left "&&"
%left RELOP
%left "+" "-"
%left "*" "/"
%right "!" MINUS
%left "(" ")" "[" "]" "."

/* declared non-terminals */

%type <type_node> Program ExtDefList ExtDef ExtDecList
%type <type_node> Specifier StructSpecifier OptTag Tag
%type <type_node> VarDec FunDec VarList ParamDec
%type <type_node> CompSt StmtList Stmt
%type <type_node> DefList Def DecList Dec
%type <type_node> Exp Args

%start Program

%%

/* High-level Definitions */

Program : ExtDefList {
			$$ = CreateNode(TYPE_NONTERMINAL, "Program", @$.first_line, @$.first_column);
			root = $$;
			if ($1 == NULL) root->line = start_line;
			AddChild($$, 0, $1);
			}
		;

ExtDefList	: ExtDef ExtDefList {
				$$ = CreateNode(TYPE_NONTERMINAL, "ExtDefList", @$.first_line, @$.first_column);
				AddChildren($$, 0, 2, $1, $2);
				}
		   	| /* empty */ { $$ = NULL; start_line = yylineno; }
		   	;

ExtDef 	: Specifier ExtDecList ";" {
			$$ = CreateNode(TYPE_NONTERMINAL, "ExtDef", @$.first_line, @$.first_column);
			AddChildren($$, 0, 3, $1, $2, $3);
			}
		| Specifier ";" {
			$$ = CreateNode(TYPE_NONTERMINAL, "ExtDef", @$.first_line, @$.first_column);
			AddChildren($$, 1, 2, $1, $2);
			}
		| Specifier FunDec CompSt {
			$$ = CreateNode(TYPE_NONTERMINAL, "ExtDef", @$.first_line, @$.first_column);
			AddChildren($$, 2, 3, $1, $2, $3);
			}
		/* Lab2新增 */
		| Specifier FunDec ";" {
			$$ = CreateNode(TYPE_NONTERMINAL, "ExtDef", @$.first_line, @$.first_column);
			AddChildren($$, 3, 3, $1, $2, $3);
		    }
		| error ";" { $$ = NULL; yyerrok; }
		| Specifier error ";" { $$ = NULL; yyerrok; }
		| Specifier ExtDecList error ";" { $$ = NULL; yyerrok; }
		| Specifier FunDec error CompSt { $$ = NULL; yyerrok; }
		;

ExtDecList	: VarDec {
				$$ = CreateNode(TYPE_NONTERMINAL, "ExtDecList", @$.first_line, @$.first_column);
				AddChild($$, 0, $1);
				}
			| VarDec "," ExtDecList {
				$$ = CreateNode(TYPE_NONTERMINAL, "ExtDecList", @$.first_line, @$.first_column);
				AddChildren($$, 1, 3, $1, $2, $3);
				}
			;

// Specifiers

Specifier 	: TYPE {
				$$ = CreateNode(TYPE_NONTERMINAL, "Specifier", @$.first_line, @$.first_column);
				AddChild($$, 0, $1);
				}
			| StructSpecifier {
				$$ = CreateNode(TYPE_NONTERMINAL, "Specifier", @$.first_line, @$.first_column);
				AddChild($$, 1, $1);
				}
			;

StructSpecifier : STRUCT OptTag "{" DefList "}" {
					$$ = CreateNode(TYPE_NONTERMINAL, "StructSpecifier", @$.first_line, @$.first_column);
					AddChildren($$, 0, 5, $1, $2, $3, $4, $5);
					}
				| STRUCT Tag {
					$$ = CreateNode(TYPE_NONTERMINAL, "StructSpecifier", @$.first_line, @$.first_column);
					AddChildren($$, 1, 2, $1, $2);
					}
				| STRUCT OptTag "{" DefList error "}" { $$ = NULL; yyerrok; }
				| STRUCT error { $$ = NULL; yyerrok; }
				| STRUCT error IF "{" DefList "}" { $$ = NULL; yyerrok; }
				| STRUCT error ELSE "{" DefList "}" { $$ = NULL; yyerrok; }
				| STRUCT error WHILE "{" DefList "}" { $$ = NULL; yyerrok; }
				| STRUCT error STRUCT "{" DefList "}" { $$ = NULL; yyerrok; }
				;

OptTag	: ID {
			$$ = CreateNode(TYPE_NONTERMINAL, "OptTag", @$.first_line, @$.first_column);
			AddChild($$, 0, $1);
			}
		| /* empty */ { $$ = NULL; }
		;

Tag 	: ID {
			$$ = CreateNode(TYPE_NONTERMINAL, "Tag", @$.first_line, @$.first_column);
			AddChild($$, 0, $1);
			}
		;

// Declarators

VarDec	: ID %prec REDUCE_ERROR {
			$$ = CreateNode(TYPE_NONTERMINAL, "VarDec", @$.first_line, @$.first_column);
			AddChild($$, 0, $1);
			}
		| VarDec "[" INT "]" {
			$$ = CreateNode(TYPE_NONTERMINAL, "VarDec", @$.first_line, @$.first_column);
			AddChildren($$, 1, 4, $1, $2, $3, $4);
			}
		| VarDec "[" error { $$ = NULL; yyerrok; }
		| VarDec "[" INT error { $$ = NULL; yyerrok; }
		;

FunDec 	: ID "(" VarList ")" {
			$$ = CreateNode(TYPE_NONTERMINAL, "FunDec", @$.first_line, @$.first_column);
			AddChildren($$, 0, 4, $1, $2, $3, $4);
			}
		| ID "(" ")" {
			$$ = CreateNode(TYPE_NONTERMINAL, "FunDec", @$.first_line, @$.first_column);
			AddChildren($$, 1, 3, $1, $2, $3);
			}
		| ID error { $$ = NULL; yyerrok; }
		| ID "(" error { $$ = NULL; yyerrok; }
		| ID "(" VarList error { $$ = NULL; yyerrok; }
		;

VarList : ParamDec "," VarList {
			$$ = CreateNode(TYPE_NONTERMINAL, "VarList", @$.first_line, @$.first_column);
			AddChildren($$, 0, 3, $1, $2, $3);
			}
		| ParamDec {
			$$ = CreateNode(TYPE_NONTERMINAL, "VarList", @$.first_line, @$.first_column);
			AddChild($$, 1, $1);
			}
		;

ParamDec : Specifier VarDec {
			$$ = CreateNode(TYPE_NONTERMINAL, "ParamDec", @$.first_line, @$.first_column);
			AddChildren($$, 0, 2, $1, $2);
			}
		 | error VarDec { $$ = NULL; yyerrok; }
		 | Specifier error { $$ = NULL; yyerrok; }
		 ;

// Statements

CompSt	: "{" DefList StmtList "}" {
			$$ = CreateNode(TYPE_NONTERMINAL, "CompSt", @$.first_line, @$.first_column);
			AddChildren($$, 0, 4, $1, $2, $3, $4);
			}
		| "{" DefList error "}" { $$ = NULL; yyerrok; }
		;

StmtList : Stmt StmtList {
			$$ = CreateNode(TYPE_NONTERMINAL, "StmtList", @$.first_line, @$.first_column);
			AddChildren($$, 0, 2, $1, $2);
			}
		 | /* empty */ { $$ = NULL; }
		 ;

Stmt 	: Exp ";" {
			$$ = CreateNode(TYPE_NONTERMINAL, "Stmt", @$.first_line, @$.first_column);
			AddChildren($$, 0, 2, $1, $2);
			}
		| CompSt {
			$$ = CreateNode(TYPE_NONTERMINAL, "Stmt", @$.first_line, @$.first_column);
			AddChild($$, 1, $1);
			}
		| RETURN Exp ";" {
			$$ = CreateNode(TYPE_NONTERMINAL, "Stmt", @$.first_line, @$.first_column);
			AddChildren($$, 2, 3, $1, $2, $3);
			}
		| IF "(" Exp ")" Stmt %prec LOWER_THAN_ELSE {
			$$ = CreateNode(TYPE_NONTERMINAL, "Stmt", @$.first_line, @$.first_column);
			AddChildren($$, 3, 5, $1, $2, $3, $4, $5);
			}
		| IF "(" Exp ")" Stmt ELSE Stmt {
			$$ = CreateNode(TYPE_NONTERMINAL, "Stmt", @$.first_line, @$.first_column);
			AddChildren($$, 4, 7, $1, $2, $3, $4, $5, $6, $7);
			}
		| WHILE "(" Exp ")" Stmt {
			$$ = CreateNode(TYPE_NONTERMINAL, "Stmt", @$.first_line, @$.first_column);
			AddChildren($$, 5, 5, $1, $2, $3, $4, $5);
			}
		/* 处理末尾分号缺失 */
		| Exp error { $$ = NULL; yyerrok; }
		| RETURN Exp error { $$ = NULL; yyerrok; }
		/* 解决在StmtList中出现变量定义 */
		| error ";" { $$ = NULL; yyerrok; }
		| Exp error ";" { $$ = NULL; yyerrok; }
		| RETURN error ";" { $$ = NULL; yyerrok; }
		| IF error Stmt %prec LOWER_THAN_ELSE { $$ = NULL; yyerrok; }
		| IF error Stmt ELSE Stmt { $$ = NULL; yyerrok; }
		| WHILE error Stmt { $$ = NULL; yyerrok; }
		| IF "(" Exp error Stmt %prec LOWER_THAN_ELSE { $$ = NULL; yyerrok; }
		| IF "(" Exp error Stmt ELSE Stmt { $$ = NULL; yyerrok; }
		| WHILE "(" Exp error Stmt { $$ = NULL; yyerrok; }
		;

// Local Definitions

DefList : Def DefList {
			$$ = CreateNode(TYPE_NONTERMINAL, "DefList", @$.first_line, @$.first_column);
			AddChildren($$, 0, 2, $1, $2);
			}
		| /* empty */ { $$ = NULL; }
		;

Def 	: Specifier DecList ";" {
			$$ = CreateNode(TYPE_NONTERMINAL, "Def", @$.first_line, @$.first_column);
			AddChildren($$, 0, 3, $1, $2, $3);
			}
		| Specifier error ";" { $$ = NULL; yyerrok; }
		| Specifier DecList error ";" { $$ = NULL; yyerrok; }
		;

DecList : Dec {
			$$ = CreateNode(TYPE_NONTERMINAL, "DecList", @$.first_line, @$.first_column);
			AddChild($$, 0, $1);
			}
		| Dec "," DecList {
			$$ = CreateNode(TYPE_NONTERMINAL, "DecList", @$.first_line, @$.first_column);
			AddChildren($$, 1, 3, $1, $2, $3);
			}
		;

Dec 	: VarDec {
			$$ = CreateNode(TYPE_NONTERMINAL, "Dec", @$.first_line, @$.first_column);
			AddChild($$, 0, $1);
			}
		| VarDec "=" Exp {
			$$ = CreateNode(TYPE_NONTERMINAL, "Dec", @$.first_line, @$.first_column);
			AddChildren($$, 1, 3, $1, $2, $3);
			}
		;

Exp    : Exp "=" Exp {
			$$ = CreateNode(TYPE_NONTERMINAL, "Exp", @$.first_line, @$.first_column);
			AddChildren($$, 0, 3, $1, $2, $3);
			}
		| Exp "&&" Exp {
			$$ = CreateNode(TYPE_NONTERMINAL, "Exp", @$.first_line, @$.first_column);
			AddChildren($$, 1, 3, $1, $2, $3);
			}
		| Exp "||" Exp {
			$$ = CreateNode(TYPE_NONTERMINAL, "Exp", @$.first_line, @$.first_column);
			AddChildren($$, 2, 3, $1, $2, $3);
			}
		| Exp RELOP Exp {
			$$ = CreateNode(TYPE_NONTERMINAL, "Exp", @$.first_line, @$.first_column);
			AddChildren($$, 3, 3, $1, $2, $3);
			}
		| Exp "+" Exp {
			$$ = CreateNode(TYPE_NONTERMINAL, "Exp", @$.first_line, @$.first_column);
			AddChildren($$, 4, 3, $1, $2, $3);
			}
		| Exp "-" Exp {
			$$ = CreateNode(TYPE_NONTERMINAL, "Exp", @$.first_line, @$.first_column);
			AddChildren($$, 5, 3, $1, $2, $3);
			}
		| Exp "*" Exp {
			$$ = CreateNode(TYPE_NONTERMINAL, "Exp", @$.first_line, @$.first_column);
			AddChildren($$, 6, 3, $1, $2, $3);
			}
		| Exp "/" Exp {
			$$ = CreateNode(TYPE_NONTERMINAL, "Exp", @$.first_line, @$.first_column);
			AddChildren($$, 7, 3, $1, $2, $3);
			}
		| "(" Exp ")" {
			$$ = CreateNode(TYPE_NONTERMINAL, "Exp", @$.first_line, @$.first_column);
			AddChildren($$, 8, 3, $1, $2, $3);
			}
		| "-" Exp %prec MINUS {
			$$ = CreateNode(TYPE_NONTERMINAL, "Exp", @$.first_line, @$.first_column);
			AddChildren($$, 9, 2, $1, $2);
			}
		| "!" Exp {
			$$ = CreateNode(TYPE_NONTERMINAL, "Exp", @$.first_line, @$.first_column);
			AddChildren($$, 10, 2, $1, $2);
			}
		| ID "(" Args ")" {
			$$ = CreateNode(TYPE_NONTERMINAL, "Exp", @$.first_line, @$.first_column);
			AddChildren($$, 11, 4, $1, $2, $3, $4);
			}
		| ID "(" ")" {
			$$ = CreateNode(TYPE_NONTERMINAL, "Exp", @$.first_line, @$.first_column);
			AddChildren($$, 12, 3, $1, $2, $3);
			}
		| Exp "[" Exp "]" {
			$$ = CreateNode(TYPE_NONTERMINAL, "Exp", @$.first_line, @$.first_column);
			AddChildren($$, 13, 4, $1, $2, $3, $4);
			}
		| Exp "." ID {
			$$ = CreateNode(TYPE_NONTERMINAL, "Exp", @$.first_line, @$.first_column);
			AddChildren($$, 14, 3, $1, $2, $3);
			}
		| ID {
			$$ = CreateNode(TYPE_NONTERMINAL, "Exp", @$.first_line, @$.first_column);
			AddChild($$, 15, $1);
			}
		| INT {
			$$ = CreateNode(TYPE_NONTERMINAL, "Exp", @$.first_line, @$.first_column);
			AddChild($$, 16, $1);
			}
		| FLOAT {
			$$ = CreateNode(TYPE_NONTERMINAL, "Exp", @$.first_line, @$.first_column);
			AddChild($$, 17, $1);
			}
		| error "." Exp    %prec "." { $$ = NULL; yyerrok; }
		| Exp "." error    %prec "." { $$ = NULL; yyerrok; }
		| Exp "=" error    %prec "=" { $$ = NULL; yyerrok; }
		| Exp "&&" error   %prec "&&" { $$ = NULL; yyerrok; }
		| Exp "||" error   %prec "||" { $$ = NULL; yyerrok; }
		| Exp RELOP error  %prec RELOP { $$ = NULL; yyerrok; }
		| Exp "+" error    %prec "+" { $$ = NULL; yyerrok; }
		| Exp "-" error    %prec "-" { $$ = NULL; yyerrok; }
		| Exp "*" error    %prec "*" { $$ = NULL; yyerrok; }
		| Exp "/" error    %prec "/" { $$ = NULL; yyerrok; }
		| error "="        %prec "=" { $$ = NULL; yyerrok; }
		| error "&&"       %prec "&&" { $$ = NULL; yyerrok; }
		| error "||"       %prec "||" { $$ = NULL; yyerrok; }
		| error RELOP      %prec RELOP { $$ = NULL; yyerrok; }
		| error "+"        %prec "+" { $$ = NULL; yyerrok; }
		| error "-"        %prec "-" { $$ = NULL; yyerrok; }
		| error "*"        %prec "*" { $$ = NULL; yyerrok; }
		| error "/"        %prec "/" { $$ = NULL; yyerrok; }
		| "(" error ")" { $$ = NULL; yyerrok; }
		| "-" error        %prec MINUS { $$ = NULL; yyerrok; }
		| "!" error        %prec "!" { $$ = NULL; yyerrok; }
		| ID "(" error ")" { $$ = NULL; yyerrok; }
		| Exp "[" error "]" { $$ = NULL; yyerrok; }
		| ID "(" Args error { $$ = NULL; yyerrok; }
		| Exp "[" Exp error { $$ = NULL; yyerrok; }
		;

Args    : Exp "," Args {
			$$ = CreateNode(TYPE_NONTERMINAL, "Args", @$.first_line, @$.first_column);
			AddChildren($$, 0, 3, $1, $2, $3);
			}
		| Exp {
			$$ = CreateNode(TYPE_NONTERMINAL, "Args", @$.first_line, @$.first_column);
			AddChild($$, 1, $1);
			}
		;

%%

void yyerror(const char* msg) {
	if (errline >= yylineno) return;
	errline = yylineno;
	extern char* yytext;
	fprintf(stderr, "Error type B at Line %d: %s, near \"%s\".\n", yylineno, msg, yytext);
}
