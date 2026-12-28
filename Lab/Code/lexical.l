%{
    #include "syntax.tab.h"
    #include "tree.h"
    #include <stdio.h>
    #include <stdlib.h>

    extern YYSTYPE yylval;
    int lexnerrs = 0;
    int errline = -1;
    int comment_start = 0;

    enum {
        ID_ERROR = 1,
        OCT_ERROR,
        HEX_ERROR,
        COMMENT_ERROR,
        UNDEFINED_ERROR
    };

    static void error_handle(int error_code) {
        lexnerrs += 1;
        int report_line = (error_code == COMMENT_ERROR) ? comment_start : yylineno;
        if (errline >= report_line) return;
        errline = report_line;
        switch (error_code) {
            case UNDEFINED_ERROR: fprintf(stderr, "Error type A at Line %d: Mysterious characters \"%s\".\n", yylineno, yytext); break;
            case ID_ERROR: fprintf(stderr, "Error type A at Line %d: Illegal Identifier \"%s\".\n", yylineno, yytext); break;
            case OCT_ERROR: fprintf(stderr, "Error type A at Line %d: Illegal octal number \"%s\".\n", yylineno, yytext); break;
            case HEX_ERROR: fprintf(stderr, "Error type A at Line %d: Illegal hexadecimal number \"%s\".\n", yylineno, yytext); break;
            case COMMENT_ERROR: fprintf(stderr, "Error type A at Line %d: Unclosed comment \"/*\".\n", comment_start); break;
            default: fprintf(stderr, "Error type A at Line %d: Unhandled Error.\n", yylineno); break;
        }
    }

    /* Get locations */
    int yycolumn = 1;
    #define YY_USER_ACTION \
        yylloc.first_line = yylloc.last_line = yylineno; \
        yylloc.first_column = yycolumn; \
        yylloc.last_column = yycolumn + yyleng - 1; \
        yycolumn += yyleng;

    static long long Conv2Dec(int base);
%}

/* regular definitions */
delim           [ \t\r]
ws              {delim}+
letter_         [A-Za-z_]
digit           [0-9]
/* int */
dec             0|([1-9][0-9]*)
oct             0[0-7]+
hex             0[xX]([0-9]|[A-Fa-f])+
/* float */
float           [0-9]+\.[0-9]+
float_sci       (([0-9]+\.[0-9]*)|([0-9]*\.[0-9]+))[Ee][+-]?[0-9]+

id              {letter_}({letter_}|{digit})*

comment1        "//"[^\n]*

/* error case (应该在正确情况之后) 八进制与十进制错误存在冲突 */
id_error        [0-9]({digit}*{letter_}{digit}*)+
oct_error       0([0-7]*[89][0-7]*)+
hex_error       0[xX](([0-9]|[A-Fa-f])*[G-Zg-z]([0-9]|[A-Fa-f])*)+

%s COMMENT2

%option yylineno noyywrap nounput noinput

%%

<INITIAL>{
    {ws}        {/* no action and no return */}
    {comment1}  {/* single-line comment; trailing newline handled by \n rule */}
    "/*"        {comment_start = yylineno; BEGIN(COMMENT2);}
    "\n"        {yycolumn = 1;}
    "if"        {yylval.type_node = CreateNode(TYPE_TERMINAL, "IF", yylineno, yylloc.first_column); return IF;}
    "else"      {yylval.type_node = CreateNode(TYPE_TERMINAL, "ELSE", yylineno, yylloc.first_column); return ELSE;}
    "while"     {yylval.type_node = CreateNode(TYPE_TERMINAL, "WHILE", yylineno, yylloc.first_column); return WHILE;}
    "struct"    {yylval.type_node = CreateNode(TYPE_TERMINAL, "STRUCT", yylineno, yylloc.first_column); return STRUCT;}
    "return"    {yylval.type_node = CreateNode(TYPE_TERMINAL, "RETURN", yylineno, yylloc.first_column); return RETURN;}
    "int"       {yylval.type_node = CreateNode(TYPE_TYPE, "int", yylineno, yylloc.first_column); return TYPE;}
    "float"     {yylval.type_node = CreateNode(TYPE_TYPE, "float", yylineno, yylloc.first_column); return TYPE;}
    {dec}       {yylval.type_node = CreateNode(TYPE_INT, yytext, yylineno, yylloc.first_column); return INT;}
    {oct}       {char buf[64]; snprintf(buf, sizeof(buf), "%lld", Conv2Dec(8)); yylval.type_node = CreateNode(TYPE_INT, buf, yylineno, yylloc.first_column); return INT;}
    {hex}       {char buf[64]; snprintf(buf, sizeof(buf), "%lld", Conv2Dec(16)); yylval.type_node = CreateNode(TYPE_INT, buf, yylineno, yylloc.first_column); return INT;}
    {float}     |
    {float_sci} {yylval.type_node = CreateNode(TYPE_FLOAT, yytext, yylineno, yylloc.first_column); return FLOAT;}
    {id}        {yylval.type_node = CreateNode(TYPE_ID, yytext, yylineno, yylloc.first_column); return ID;}
    ";"         {yylval.type_node = CreateNode(TYPE_TERMINAL, "SEMI", yylineno, yylloc.first_column); return SEMI;}
    ","         {yylval.type_node = CreateNode(TYPE_TERMINAL, "COMMA", yylineno, yylloc.first_column); return COMMA;}
    "="         {yylval.type_node = CreateNode(TYPE_TERMINAL, "ASSIGNOP", yylineno, yylloc.first_column); return ASSIGNOP;}
    ">"         {yylval.type_node = CreateNode(TYPE_RELOP, "GT", yylineno, yylloc.first_column); return RELOP;}
    "<"         {yylval.type_node = CreateNode(TYPE_RELOP, "LT", yylineno, yylloc.first_column); return RELOP;}
    ">="        {yylval.type_node = CreateNode(TYPE_RELOP, "GE", yylineno, yylloc.first_column); return RELOP;}
    "<="        {yylval.type_node = CreateNode(TYPE_RELOP, "LE", yylineno, yylloc.first_column); return RELOP;}
    "=="        {yylval.type_node = CreateNode(TYPE_RELOP, "EQ", yylineno, yylloc.first_column); return RELOP;}
    "!="        {yylval.type_node = CreateNode(TYPE_RELOP, "NE", yylineno, yylloc.first_column); return RELOP;}
    "&&"        {yylval.type_node = CreateNode(TYPE_TERMINAL, "AND", yylineno, yylloc.first_column); return AND;}
    "||"        {yylval.type_node = CreateNode(TYPE_TERMINAL, "OR", yylineno, yylloc.first_column); return OR;}
    "."         {yylval.type_node = CreateNode(TYPE_TERMINAL, "DOT", yylineno, yylloc.first_column); return DOT;}
    "!"         {yylval.type_node = CreateNode(TYPE_TERMINAL, "NOT", yylineno, yylloc.first_column); return NOT;}
    "+"         {yylval.type_node = CreateNode(TYPE_TERMINAL, "PLUS", yylineno, yylloc.first_column); return PLUS;}
    "-"         {yylval.type_node = CreateNode(TYPE_TERMINAL, "MINUS", yylineno, yylloc.first_column); return SUB;}
    "*"         {yylval.type_node = CreateNode(TYPE_TERMINAL, "STAR", yylineno, yylloc.first_column); return STAR;}
    "/"         {yylval.type_node = CreateNode(TYPE_TERMINAL, "DIV", yylineno, yylloc.first_column); return DIV;}
    "("         {yylval.type_node = CreateNode(TYPE_TERMINAL, "LP", yylineno, yylloc.first_column); return LP;}
    ")"         {yylval.type_node = CreateNode(TYPE_TERMINAL, "RP", yylineno, yylloc.first_column); return RP;}
    "["         {yylval.type_node = CreateNode(TYPE_TERMINAL, "LB", yylineno, yylloc.first_column); return LB;}
    "]"         {yylval.type_node = CreateNode(TYPE_TERMINAL, "RB", yylineno, yylloc.first_column); return RB;}
    "{"         {yylval.type_node = CreateNode(TYPE_TERMINAL, "LC", yylineno, yylloc.first_column); return LC;}
    "}"         {yylval.type_node = CreateNode(TYPE_TERMINAL, "RC", yylineno, yylloc.first_column); return RC;}
    {oct_error} {error_handle(OCT_ERROR); yylval.type_node = NULL; return INT;}
    {hex_error} {error_handle(HEX_ERROR); yylval.type_node = NULL; return INT;}
    {id_error}  {error_handle(ID_ERROR); yylval.type_node = NULL; return ID;}
    .           {error_handle(UNDEFINED_ERROR);}
}

<COMMENT2>{
    "*/"        {BEGIN(INITIAL);}
    "\n"        {yycolumn = 1;}
    .           {/* no action and no return */}
    <<EOF>>     {error_handle(COMMENT_ERROR); yyterminate();}
}

%%

static long long Conv2Dec(int base)
{
    unsigned long long val = 0;
    switch (base) {
        case 10:
            return strtoll(yytext, NULL, 10);
        case 8:
            val = strtoull(yytext + 1, NULL, 8);
            return (long long)val;
        case 16:
            val = strtoull(yytext + 2, NULL, 16);
            return (long long)val;
        default:
            return 0;
    }
}
