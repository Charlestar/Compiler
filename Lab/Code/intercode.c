#include "intercode.h"

#include <limits.h>
#include <stdarg.h>

#define DEBUG FALSE

// 用于统计当前已分配的变量/临时变量/标签编号
static int temp_var_id = 0;
static int label_id = 0;
static int var_id = 0;

static InterCode* interhead = NULL;
static InterCode* now = NULL;
static Operand* op_pool_head = NULL;

static int isStruct[MAX_DEPTH];
static int isFuncParam = FALSE;
static FILE* dest_stream = NULL;

static void Program(Node* node);
static void ExtDefList(Node* node);
static void ExtDef(Node* node);
static void ExtDecList(Type* type, Node* node);
static Type* Specifier(Node* node);
static Type* StructSpecifier(Node* node);
static const char* VarDec(HashNode* hash, Node* node);
static HashNode* FunDec(Type* return_type, Node* fun_dec, int is_def);
static FieldList* VarList(Node* node, int is_def);
static void ParamDec(Node* param_dec, int is_def);
static void CompSt(Node* node, Type* return_type);
static void StmtList(Node* node, Type* return_type);
static void Stmt(Node* node, Type* return_type);
static FieldList* DefList(Node* node);
static void Def(Node* node);
static void DecList(Type* type, Node* node);
static void Dec(Type* type, Node* node);
static Operand* Exp(Node* node);
static void Args(Node* node, InterCode** local_arg_list);
static int hasSideEffect(Node* node);

static void addCode(InterCode* code);
static void removeCode(InterCode* code);
static void printOp(Operand* op);
static void printCode(InterCode* code);
static Operand* initOP(int kind);
static Operand* initTempVar(void);
static Operand* initLabel(void);
static Operand* initOPid(int kind, int id);
static Operand* initOPval(long long val);
static Operand* initOPfloat(float flt);
static Operand* initOPstr(int kind, const char* str);
static Operand* initVar(HashNode* hashnode);
static InterCode* initInterCode(int auto_add, int kind, ...);
static int getRelop(Node* node);
static int getSize(Type* type);
static Operand* getMem(Operand* op);
static int findFieldPos(Type* type, const char* name);
static void translate_Cond(Node* node, Operand* L_true, Operand* L_false);
static Type* findFieldID(Type* type, const char* name);
static void copyMem(Operand* l, Operand* r);
static void copyValue(Operand* l, Operand* r);
static void optimize(void);
static void freeIRResources(void);

void printInterCode(FILE* stream)
{
    if (stream == NULL || root == NULL) return;
    if (TRUE == DEBUG) printf("Start IR ...\n");

    temp_var_id = 0;
    label_id = 0;
    var_id = 0;
    op_pool_head = NULL;
    isFuncParam = FALSE;
    memset(isStruct, FALSE, sizeof(isStruct));

    interhead = (InterCode*)calloc(1, sizeof(InterCode));
    if (interhead == NULL) {
        perror("calloc");
        exit(EXIT_FAILURE);
    }
    now = interhead;

    resetSymbolTable();
    initHashTable();

    Program(root);
    optimize();

    if (TRUE == DEBUG) printf("Start Print Code ...\n");
    dest_stream = stream;
    InterCode* prt = interhead->next;
    while (prt != NULL) {
        printCode(prt);
        prt = prt->next;
    }

    freeIRResources();
    resetSymbolTable();
}

static void freeIRResources(void)
{
    InterCode* cur = interhead;
    while (cur != NULL) {
        InterCode* next = cur->next;
        free(cur);
        cur = next;
    }
    interhead = NULL;
    now = NULL;

    Operand* op = op_pool_head;
    while (op != NULL) {
        Operand* next = op->next_alloc;
        free(op);
        op = next;
    }
    op_pool_head = NULL;
}

static Operand* initOP(int kind)
{
    Operand* op = (Operand*)calloc(1, sizeof(Operand));
    if (op == NULL) {
        perror("calloc");
        exit(EXIT_FAILURE);
    }
    op->kind = kind;
    op->isAddress = FALSE;
    op->type = NULL;
    op->next_alloc = op_pool_head;
    op_pool_head = op;
    return op;
}

static Operand* initOPid(int kind, int id)
{
    Operand* op = initOP(kind);
    op->u.id = id;
    op->type = &Type_int;
    return op;
}

static Operand* initOPval(long long val)
{
    Operand* op = initOP(OP_INT);
    op->u.val = val;
    op->type = &Type_int;
    return op;
}

static Operand* initOPfloat(float flt)
{
    Operand* op = initOP(OP_FLOAT);
    op->u.f = flt;
    op->type = &Type_float;
    return op;
}

static Operand* initOPstr(int kind, const char* str)
{
    Operand* op = initOP(kind);
    op->u.name = str;
    return op;
}

static InterCode* initInterCode(int auto_add, int kind, ...)
{
    InterCode* code = (InterCode*)calloc(1, sizeof(InterCode));
    if (code == NULL) {
        perror("calloc");
        exit(EXIT_FAILURE);
    }
    code->kind = kind;

    va_list op_list;
    va_start(op_list, kind);
    if (CODE_ASSIGN == kind) {
        code->u.assign.left = va_arg(op_list, Operand*);
        code->u.assign.right = va_arg(op_list, Operand*);
    } else if (CODE_LABEL == kind || CODE_FUNCTION == kind || CODE_GOTO == kind || CODE_RETURN == kind ||
               CODE_ARG == kind || CODE_PARAM == kind || CODE_READ == kind || CODE_WRITE == kind) {
        code->u.monop.op = va_arg(op_list, Operand*);
    } else if (CODE_ADD == kind || CODE_SUB == kind || CODE_MUL == kind || CODE_DIV == kind) {
        code->u.binop.result = va_arg(op_list, Operand*);
        code->u.binop.op1 = va_arg(op_list, Operand*);
        code->u.binop.op2 = va_arg(op_list, Operand*);
    } else if (CODE_IFGOTO == kind) {
        code->u.ifgoto.op1 = va_arg(op_list, Operand*);
        code->u.ifgoto.relop = va_arg(op_list, Operand*);
        code->u.ifgoto.op2 = va_arg(op_list, Operand*);
        code->u.ifgoto.dest = va_arg(op_list, Operand*);
    } else if (CODE_DEC == kind) {
        code->u.decop.op = va_arg(op_list, Operand*);
        code->u.decop.size = va_arg(op_list, Operand*);
    } else {
        fprintf(stderr, "Wrong Code Type!\n");
    }
    va_end(op_list);
    code->next = NULL;
    code->prev = NULL;
    if (TRUE == auto_add) addCode(code);
    return code;
}

/*
Program : ExtDefList
*/
static void Program(Node* node)
{
    if (NULL == node) return;
    ExtDefList(node->children[0]);
}

/*
ExtDefList : ExtDef ExtDefList
           | %empty
*/
static void ExtDefList(Node* node)
{
    if (NULL == node) return;
    if (TRUE == DEBUG) printf("ExtDefList\n");
    Node* ext_def_list = node;
    while (ext_def_list != NULL) {
        ExtDef(ext_def_list->children[0]);
        ext_def_list = ext_def_list->children[1];
    }
}

/*
ExtDef 	: Specifier ExtDecList ";"  0
        | Specifier ";"             1
        | Specifier FunDec CompSt   2
        | Specifier FunDec ";"      3
*/
static void ExtDef(Node* node)
{
    if (NULL == node) return;
    if (TRUE == DEBUG) printf("ExtDef\n");
    Type* type = Specifier(node->children[0]);
    if (NULL == type) return;
    if (2 == node->prod_id) {  // Specifier FunDec CompSt
        HashNode* func = FunDec(type, node->children[1], TRUE);
        if (NULL == func) return;
        func->type->u.function.status = DEF;
        HashNode* exist = findSymbol(func->name);
        if (exist != NULL && exist->depth == depth && exist->type->kind == FUNCTION) {
            delSymbol(exist);
        }
        insertSymbol(func);
        CompSt(node->children[2], func->type->u.function.return_type);
    } else if (3 == node->prod_id) {  // Specifier FunDec ";" (prototype declaration only)
        HashNode* func = FunDec(type, node->children[1], FALSE);
        delField(depth + 1);
        if (NULL == func) return;
        func->type->u.function.status = DEC;
        if (findSymbol(func->name) == NULL) {
            insertSymbol(func);
        } else {
            free(func);
        }
    } else if (1 == node->prod_id) {
        return;
    } else if (0 == node->prod_id) {
        ExtDecList(type, node->children[1]);
    } else {
        fprintf(stderr, "Wrong ExtDef prod_id!\n");
    }
}

/*
ExtDecList : VarDec
           | VarDec , ExtDecList
*/
static void ExtDecList(Type* type, Node* node)
{
    if (TRUE == DEBUG) printf("ExtDecList\n");
    Node* ext_dec_list = node;
    while (ext_dec_list != NULL) {
        HashNode* hash = initSymbol(NULL, type, depth);
        VarDec(hash, ext_dec_list->children[0]);
        insertSymbol(hash);
        ext_dec_list = ext_dec_list->children[2];
    }
}

/*
Specifier : TYPE                0
          | StructSpecifier     1
*/
static Type* Specifier(Node* node)
{
    if (NULL == node) return NULL;
    if (TRUE == DEBUG) printf("Specifier\n");
    if (0 == node->prod_id) {
        if (0 == strcmp(node->children[0]->data.str, "int")) {
            return &Type_int;
        } else {
            return &Type_float;
        }
    } else {
        return StructSpecifier(node->children[0]);
    }
}

/*
StructSpecifier : STRUCT OptTag { DefList }     0
                | STRUCT Tag                    1
*/
static Type* StructSpecifier(Node* node)
{
    if (NULL == node) return NULL;
    if (TRUE == DEBUG) printf("StructSpecifier\n");
    if (0 == node->prod_id) {  // STRUCT OptTag { DefList }
        Type* type = allocType(STRUCTURE);
        type->u.structure = initFieldList(NULL, NULL);

        FieldList* structure = type->u.structure;
        push();
        isStruct[depth] = TRUE;
        structure->next = DefList(node->children[3]);
        isStruct[depth] = FALSE;
        pop();
        if (NULL != node->children[1]) {
            structure->name = node->children[1]->children[0]->data.str;
            if (findSymbol(structure->name) == NULL) {
                HashNode* struct_type = initSymbol(structure->name, type, 0);
                insertSymbol(struct_type);
            }
        }
        return type;
    } else {  // STRUCT Tag
        const char* name = node->children[1]->children[0]->data.str;
        HashNode* struct_type = findSymbol(name);
        return struct_type != NULL ? struct_type->type : NULL;
    }
}

/*
VarDec : ID                 0
       | VarDec [ INT ]     1
*/
static const char* VarDec(HashNode* hash, Node* node)
{
    if (NULL == node || NULL == hash) return NULL;
    if (TRUE == DEBUG) printf("VarDec\n");
    if (node->prod_id == 0) {
        hash->name = node->children[0]->data.str;
        if (depth > 0 && hash->type != NULL && !isFuncParam && !isStruct[depth] &&
            (ARRAY == hash->type->kind || STRUCTURE == hash->type->kind)) {
            Operand* size = initOPval(getSize(hash->type));
            Operand* obj = initVar(hash);
            obj->isAddress = FALSE;
            initInterCode(TRUE, CODE_DEC, obj, size);
        }
        return hash->name;
    } else {
        Type* arr = allocType(ARRAY);
        arr->u.array.size = (int)node->children[2]->data.i;
        arr->u.array.elem = hash->type;
        arr->u.array.dim = (hash->type != NULL && hash->type->kind == ARRAY)
                               ? (hash->type->u.array.dim + 1)
                               : 1;
        arr->u.array.space = getSize(arr->u.array.elem);
        hash->type = arr;
        return VarDec(hash, node->children[0]);
    }
}

/*
FunDec : ID ( VarList )     0
       | ID ( )             1
*/
static HashNode* FunDec(Type* return_type, Node* node, int is_def)
{
    if (NULL == node) return NULL;
    if (TRUE == DEBUG) printf("FunDec\n");

    Type* type = allocType(FUNCTION);
    type->u.function.return_type = return_type;
    HashNode* hash = initSymbol(node->children[0]->data.str, type, depth);

    if (is_def) {
        Operand* func = initOPstr(OP_FUNCTION, hash->name);
        initInterCode(TRUE, CODE_FUNCTION, func);
    }

    if (1 == node->prod_id) {  // ID ( )
        type->u.function.params = NULL;
    } else {  // ID ( VarList )
        depth += 1;
        isFuncParam = TRUE;
        type->u.function.params = VarList(node->children[2], is_def);
        isFuncParam = FALSE;
        depth -= 1;
    }
    return hash;
}

/*
VarList : ParamDec , VarList
        | ParamDec
*/
static FieldList* VarList(Node* node, int is_def)
{
    if (TRUE == DEBUG) printf("VarList\n");
    Node* var_list = node;
    while (var_list != NULL) {
        ParamDec(var_list->children[0], is_def);
        var_list = var_list->children[2];
    }
    return conv2FieldList(depth);
}

/*
ParamDec : Specifier VarDec
*/
static void ParamDec(Node* node, int is_def)
{
    if (NULL == node) return;
    if (TRUE == DEBUG) printf("ParamDec\n");
    Type* type = Specifier(node->children[0]);
    if (NULL == type) return;
    HashNode* hash = initSymbol(NULL, type, depth);
    VarDec(hash, node->children[1]);
    hash->is_param = TRUE;
    insertSymbol(hash);

    if (is_def) {
        Operand* param = initVar(hash);
        initInterCode(TRUE, CODE_PARAM, param);
    }
}

/*
CompSt : { DefList StmtList }
*/
static void CompSt(Node* node, Type* return_type)
{
    if (NULL == node) return;
    if (TRUE == DEBUG) printf("CompSt\n");
    push();
    DefList(node->children[1]);
    StmtList(node->children[2], return_type);
    pop();
    if (TRUE == DEBUG) printf("exit CompSt\n");
}

/*
StmtList : Stmt StmtList
         | %empty
*/
static void StmtList(Node* node, Type* return_type)
{
    if (NULL == node) return;
    if (TRUE == DEBUG) printf("StmtList\n");
    Node* stmt_list = node;
    while (stmt_list != NULL) {
        Stmt(stmt_list->children[0], return_type);
        stmt_list = stmt_list->children[1];
    }
}

/*
Stmt : Exp ;                        0
     | CompSt                       1
     | RETURN Exp ;                 2
     | IF ( Exp ) Stmt              3
     | IF ( Exp ) Stmt ELSE Stmt    4
     | WHILE ( Exp ) Stmt           5
*/
static void Stmt(Node* node, Type* return_type)
{
    if (NULL == node) return;
    if (TRUE == DEBUG) printf("Stmt\n");
    if (0 == node->prod_id) {  // Exp ;
        Exp(node->children[0]);
    } else if (1 == node->prod_id) {  // CompSt
        CompSt(node->children[0], return_type);
    } else if (2 == node->prod_id) {  // RETURN Exp ;
        Operand* op = Exp(node->children[1]);
        if (op != NULL) {
            initInterCode(TRUE, CODE_RETURN, op);
        }
    } else if (3 == node->prod_id) {  // IF ( Exp ) Stmt
        Operand* L1 = initLabel();
        Operand* L2 = initLabel();
        translate_Cond(node->children[2], L1, L2);
        initInterCode(TRUE, CODE_LABEL, L1);
        Stmt(node->children[4], return_type);
        initInterCode(TRUE, CODE_LABEL, L2);
    } else if (4 == node->prod_id) {  // IF ( Exp ) Stmt ELSE Stmt
        Operand* L1 = initLabel();
        Operand* L2 = initLabel();
        Operand* L3 = initLabel();
        translate_Cond(node->children[2], L1, L2);
        initInterCode(TRUE, CODE_LABEL, L1);
        Stmt(node->children[4], return_type);
        initInterCode(TRUE, CODE_GOTO, L3);
        initInterCode(TRUE, CODE_LABEL, L2);
        Stmt(node->children[6], return_type);
        initInterCode(TRUE, CODE_LABEL, L3);
    } else if (5 == node->prod_id) {  // WHILE ( Exp ) Stmt
        Operand* L1 = initLabel();
        Operand* L2 = initLabel();
        Operand* L3 = initLabel();
        initInterCode(TRUE, CODE_LABEL, L1);
        translate_Cond(node->children[2], L2, L3);
        initInterCode(TRUE, CODE_LABEL, L2);
        Stmt(node->children[4], return_type);
        initInterCode(TRUE, CODE_GOTO, L1);
        initInterCode(TRUE, CODE_LABEL, L3);
    } else {
        fprintf(stderr, "Wrong Stmt prod_id!\n");
    }
}

/*
DefList : Def DefList
        | %empty
*/
static FieldList* DefList(Node* node)
{
    if (NULL == node) return NULL;
    if (TRUE == DEBUG) printf("DefList\n");
    Node* def_list = node;
    while (NULL != def_list) {
        Def(def_list->children[0]);
        def_list = def_list->children[1];
    }
    if (TRUE == isStruct[depth]) {
        return conv2FieldList(depth);
    } else {
        return NULL;
    }
}

/*
Def : Specifier DecList ;
*/
static void Def(Node* node)
{
    if (NULL == node) return;
    if (TRUE == DEBUG) printf("Def\n");
    Type* type = Specifier(node->children[0]);
    if (NULL == type) return;
    DecList(type, node->children[1]);
}

/*
DecList : Dec
        | Dec , DecList
*/
static void DecList(Type* type, Node* node)
{
    if (TRUE == DEBUG) printf("DecList\n");
    Node* dec_list = node;
    while (NULL != dec_list) {
        Dec(type, dec_list->children[0]);
        dec_list = dec_list->children[2];
    }
}

/*
Dec : VarDec            0
    | VarDec = Exp      1
*/
static void Dec(Type* type, Node* node)
{
    if (NULL == node) return;
    if (TRUE == DEBUG) printf("Dec\n");
    HashNode* hash = initSymbol(NULL, type, depth);
    VarDec(hash, node->children[0]);
    insertSymbol(hash);

    if (1 == node->prod_id) {
        Operand* l = initVar(hash);
        Operand* r = Exp(node->children[2]);
        if (l != NULL && r != NULL) {
            copyValue(l, r);
        }
    }
}

static int hasSideEffect(Node* node)
{
    if (node == NULL) return FALSE;
    if (node->type == TYPE_NONTERMINAL && strcmp(node->data.str, "Exp") == 0) {
        if (node->prod_id == 0 || node->prod_id == 11 || node->prod_id == 12) {
            return TRUE;
        }
    }
    for (int i = 0; i < node->child_ptr; i++) {
        if (hasSideEffect(node->children[i])) return TRUE;
    }
    return FALSE;
}

/*
Exp : Exp "=" Exp       0
    | Exp "&&" Exp      1
    | Exp "||" Exp      2
    | Exp RELOP Exp     3
    | Exp "+" Exp       4
    | Exp "-" Exp       5
    | Exp "*" Exp       6
    | Exp "/" Exp       7
    | "(" Exp ")"       8
    | "-" Exp           9
    | "!" Exp           10
    | ID "(" Args ")"   11
    | ID "(" ")"        12
    | Exp "[" Exp "]"   13
    | Exp "." ID        14
    | ID                15
    | INT               16
    | FLOAT             17
*/
static Operand* Exp(Node* node)
{
    if (TRUE == DEBUG) printf("Exp\n");
    if (NULL == node) return NULL;
    if (16 == node->prod_id) {  // INT
        return initOPval(node->children[0]->data.i);
    } else if (17 == node->prod_id) {  // FLOAT
        return initOPfloat((float)node->children[0]->data.f);
    } else if (15 == node->prod_id) {  // ID
        const char* id_name = node->children[0]->data.str;
        HashNode* id = findSymbol(id_name);
        if (NULL == id) return NULL;
        return initVar(id);
    } else if (12 == node->prod_id) {  // ID ( )
        const char* id_name = node->children[0]->data.str;
        if (strcmp(id_name, "read") == 0) {
            Operand* t = initTempVar();
            initInterCode(TRUE, CODE_READ, t);
            return t;
        } else {
            HashNode* id = findSymbol(id_name);
            if (NULL == id) return NULL;
            Operand* t = initTempVar();
            Operand* func = initOPstr(OP_FUNCTION, id_name);
            initInterCode(TRUE, CODE_ASSIGN, t, func);
            t->type = id->type->u.function.return_type;
            return t;
        }
    } else if (11 == node->prod_id) {  // ID ( Args )
        const char* id_name = node->children[0]->data.str;
        if (strcmp(id_name, "write") == 0) {
            Operand* op = Exp(node->children[2]->children[0]);
            if (op == NULL) return initOPval(0);
            Operand* temp = getMem(op);
            initInterCode(TRUE, CODE_WRITE, temp);
            return initOPval(0);
        } else {
            HashNode* id = findSymbol(id_name);
            if (NULL == id) return NULL;

            InterCode* local_arg_list = NULL;
            Args(node->children[2], &local_arg_list);
            if (local_arg_list != NULL) {
                addCode(local_arg_list);
            }

            Operand* t = initTempVar();
            Operand* func = initOPstr(OP_FUNCTION, id->name);
            initInterCode(TRUE, CODE_ASSIGN, t, func);
            t->type = id->type->u.function.return_type;
            return t;
        }
    } else if (8 == node->prod_id) {  // ( Exp )
        return Exp(node->children[1]);
    } else if (9 == node->prod_id) {  // - Exp
        Node* exp = node->children[1];
        Operand* op = Exp(exp);
        if (NULL == op) return NULL;
        if (OP_INT == op->kind) {
            return initOPval(-op->u.val);
        } else if (OP_FLOAT == op->kind) {
            return initOPfloat(-op->u.f);
        } else {
            Operand* temp = initTempVar();
            Operand* zero = initOPval(0);
            initInterCode(TRUE, CODE_SUB, temp, zero, op);
            temp->type = op->type;
            return temp;
        }
    } else if (13 == node->prod_id) {  // Exp [ Exp ]
        Operand* arr = Exp(node->children[0]);
        if (NULL == arr || NULL == arr->type || arr->type->kind != ARRAY) return NULL;
        if (OP_VARIABLE != arr->kind) arr->isAddress = FALSE;
        Operand* index = Exp(node->children[2]);
        if (NULL == index) return NULL;

        Operand* bias = NULL;
        if (OP_INT == index->kind) {
            bias = initOPval(index->u.val * (long long)arr->type->u.array.space);
        } else {
            bias = initTempVar();
            Operand* mul_op1 = initOPval(arr->type->u.array.space);
            initInterCode(TRUE, CODE_MUL, bias, index, mul_op1);
        }

        Operand* res = initTempVar();
        initInterCode(TRUE, CODE_ADD, res, arr, bias);

        Operand* return_res = initOPid(OP_TEMP_VAR, res->u.id);
        return_res->isAddress = TRUE;
        return_res->type = arr->type->u.array.elem;
        return return_res;
    } else if (14 == node->prod_id) {  // Exp . ID
        Operand* st = Exp(node->children[0]);
        if (NULL == st || NULL == st->type || st->type->kind != STRUCTURE) return NULL;
        if (OP_VARIABLE != st->kind) st->isAddress = FALSE;
        const char* id_name = node->children[2]->data.str;

        Operand* bias = initOPval(findFieldPos(st->type, id_name));
        Operand* res = initTempVar();
        initInterCode(TRUE, CODE_ADD, res, st, bias);

        Operand* return_res = initOPid(OP_TEMP_VAR, res->u.id);
        return_res->isAddress = TRUE;
        return_res->type = findFieldID(st->type, id_name);
        return return_res;
    } else if (0 == node->prod_id) {  // Exp = Exp
        Operand* l = Exp(node->children[0]);
        Operand* r = Exp(node->children[2]);
        if (l != NULL && r != NULL) {
            copyValue(l, r);
        }
        return l;
    } else if (4 == node->prod_id || 5 == node->prod_id || 6 == node->prod_id || 7 == node->prod_id) {
        Operand* l = Exp(node->children[0]);
        Operand* r = Exp(node->children[2]);
        if (NULL == l || NULL == r) return NULL;
        Operand* t = initTempVar();
        int kind = (4 == node->prod_id) ? CODE_ADD
                 : (5 == node->prod_id) ? CODE_SUB
                 : (6 == node->prod_id) ? CODE_MUL
                                        : CODE_DIV;
        initInterCode(TRUE, kind, t, l, r);
        t->type = l->type;
        return t;
    } else {  // Exp RELOP Exp, NOT Exp, Exp AND Exp, Exp OR Exp
        Operand* L1 = initLabel();
        Operand* L2 = initLabel();
        Operand* result = initTempVar();
        initInterCode(TRUE, CODE_ASSIGN, result, initOPval(FALSE));
        translate_Cond(node, L1, L2);
        initInterCode(TRUE, CODE_LABEL, L1);
        initInterCode(TRUE, CODE_ASSIGN, result, initOPval(TRUE));
        initInterCode(TRUE, CODE_LABEL, L2);
        result->type = &Type_int;
        return result;
    }
}

/*
Args : Exp "," Args
     | Exp
*/
static void Args(Node* node, InterCode** local_arg_list)
{
    if (NULL == node) return;
    if (TRUE == DEBUG) printf("Args\n");
    Operand* op = Exp(node->children[0]);
    if (op != NULL) {
        if (OP_TEMP_VAR == op->kind && op->type != NULL &&
            (ARRAY == op->type->kind || STRUCTURE == op->type->kind)) {
            op->isAddress = FALSE;
        } else if (0 == node->prod_id && hasSideEffect(node->children[2]) &&
                   ((OP_VARIABLE == op->kind && !op->isAddress) ||
                    (OP_TEMP_VAR == op->kind && op->isAddress))) {
            // Snapshot scalar/deref argument before subsequent side-effecting arguments run
            Operand* snap = initTempVar();
            snap->type = op->type;
            initInterCode(TRUE, CODE_ASSIGN, snap, op);
            op = snap;
        }
        InterCode* arg = initInterCode(FALSE, CODE_ARG, op);
        if (NULL == *local_arg_list) {
            *local_arg_list = arg;
        } else {
            arg->next = *local_arg_list;
            (*local_arg_list)->prev = arg;
            *local_arg_list = arg;
        }
    }
    if (0 == node->prod_id) {  // Exp "," Args
        Args(node->children[2], local_arg_list);
    }
}

static Operand* getMem(Operand* op)
{
    if (op != NULL && TRUE == op->isAddress && OP_TEMP_VAR == op->kind) {
        Operand* temp = initTempVar();
        temp->type = op->type;
        initInterCode(TRUE, CODE_ASSIGN, temp, op);
        return temp;
    }
    return op;
}

static void translate_Cond(Node* node, Operand* L_true, Operand* L_false)
{
    if (NULL == node) return;
    if (8 == node->prod_id) {  // ( Exp )
        translate_Cond(node->children[1], L_true, L_false);
    } else if (3 == node->prod_id) {  // Exp := Exp RELOP Exp
        Operand* l = Exp(node->children[0]);
        Operand* r = Exp(node->children[2]);
        if (NULL == l || NULL == r) return;
        Operand* relop = initOPid(OP_RELOP, getRelop(node->children[1]));
        initInterCode(TRUE, CODE_IFGOTO, l, relop, r, L_true);
        initInterCode(TRUE, CODE_GOTO, L_false);
    } else if (10 == node->prod_id) {  // Exp := ! Exp
        translate_Cond(node->children[1], L_false, L_true);
    } else if (1 == node->prod_id) {  // Exp := Exp && Exp
        Operand* L1 = initLabel();
        translate_Cond(node->children[0], L1, L_false);
        initInterCode(TRUE, CODE_LABEL, L1);
        translate_Cond(node->children[2], L_true, L_false);
    } else if (2 == node->prod_id) {  // Exp := Exp || Exp
        Operand* L1 = initLabel();
        translate_Cond(node->children[0], L_true, L1);
        initInterCode(TRUE, CODE_LABEL, L1);
        translate_Cond(node->children[2], L_true, L_false);
    } else {
        Operand* op = Exp(node);
        if (NULL == op) return;
        if (OP_INT == op->kind) {
            initInterCode(TRUE, CODE_GOTO, op->u.val != 0 ? L_true : L_false);
            return;
        }
        Operand* zero = initOPval(0);
        initInterCode(TRUE, CODE_IFGOTO, op, initOPid(OP_RELOP, NE), zero, L_true);
        initInterCode(TRUE, CODE_GOTO, L_false);
    }
}

static void copyMem(Operand* l, Operand* r)
{
    Operand* l_addr = l;
    Operand* r_addr = r;
    if (OP_TEMP_VAR == l->kind && l->isAddress) {
        l_addr = initOPid(OP_TEMP_VAR, l->u.id);
        l_addr->type = l->type;
    }
    if (OP_TEMP_VAR == r->kind && r->isAddress) {
        r_addr = initOPid(OP_TEMP_VAR, r->u.id);
        r_addr->type = r->type;
    }
    int l_size = getSize(l->type);
    int r_size = getSize(r->type);
    int cp_size = l_size > r_size ? r_size : l_size;
    if (cp_size <= 0) return;

    Operand* size = initOPval(cp_size);
    Operand* pos = initTempVar();
    initInterCode(TRUE, CODE_ASSIGN, pos, initOPval(0));

    Operand* L1 = initLabel();
    Operand* L2 = initLabel();
    Operand* L3 = initLabel();
    initInterCode(TRUE, CODE_LABEL, L1);
    initInterCode(TRUE, CODE_IFGOTO, pos, initOPid(OP_RELOP, LT), size, L2);
    initInterCode(TRUE, CODE_GOTO, L3);

    initInterCode(TRUE, CODE_LABEL, L2);
    Operand* temp1 = initTempVar();
    Operand* temp2 = initTempVar();

    Operand* assign_t1 = initOPid(OP_TEMP_VAR, temp1->u.id);
    assign_t1->isAddress = TRUE;
    Operand* assign_t2 = initOPid(OP_TEMP_VAR, temp2->u.id);
    assign_t2->isAddress = TRUE;

    initInterCode(TRUE, CODE_ADD, temp1, l_addr, pos);
    initInterCode(TRUE, CODE_ADD, temp2, r_addr, pos);
    initInterCode(TRUE, CODE_ASSIGN, assign_t1, assign_t2);
    initInterCode(TRUE, CODE_ADD, pos, pos, initOPval(4));

    initInterCode(TRUE, CODE_GOTO, L1);
    initInterCode(TRUE, CODE_LABEL, L3);
}

static void copyValue(Operand* l, Operand* r)
{
    if (l->type != NULL && r->type != NULL &&
        ((ARRAY == l->type->kind && ARRAY == r->type->kind) ||
         (STRUCTURE == l->type->kind && STRUCTURE == r->type->kind))) {
        if (STRUCTURE == l->type->kind && STRUCTURE == r->type->kind) {
            // Struct assignment: copy field-by-field to handle structurally equivalent
            // structs whose array fields may differ in length.
            FieldList* fl = l->type->u.structure != NULL ? l->type->u.structure->next : NULL;
            FieldList* fr = r->type->u.structure != NULL ? r->type->u.structure->next : NULL;
            Operand* l_base = l;
            Operand* r_base = r;
            if (OP_TEMP_VAR == l->kind && l->isAddress) {
                l_base = initOPid(OP_TEMP_VAR, l->u.id);
                l_base->type = l->type;
            }
            if (OP_TEMP_VAR == r->kind && r->isAddress) {
                r_base = initOPid(OP_TEMP_VAR, r->u.id);
                r_base->type = r->type;
            }
            int off_l = 0, off_r = 0;
            while (fl != NULL && fr != NULL) {
                Operand* tl = initTempVar();
                Operand* tr = initTempVar();
                initInterCode(TRUE, CODE_ADD, tl, l_base, initOPval(off_l));
                initInterCode(TRUE, CODE_ADD, tr, r_base, initOPval(off_r));
                Operand* dl = initOPid(OP_TEMP_VAR, tl->u.id);
                dl->isAddress = TRUE;
                dl->type = fl->type;
                Operand* dr = initOPid(OP_TEMP_VAR, tr->u.id);
                dr->isAddress = TRUE;
                dr->type = fr->type;
                copyValue(dl, dr);
                off_l += getSize(fl->type);
                off_r += getSize(fr->type);
                fl = fl->next;
                fr = fr->next;
            }
        } else {
            copyMem(l, r);
        }
    } else {
        initInterCode(TRUE, CODE_ASSIGN, l, r);
    }
}

static void printCode(InterCode* code)
{
    if (TRUE == DEBUG) printf("printCode, kind = %d\n", code->kind);
    int k = code->kind;
    if (CODE_ASSIGN == k) {
        printOp(code->u.assign.left);
        fprintf(dest_stream, " := ");
        if (OP_FUNCTION == code->u.assign.right->kind) fprintf(dest_stream, "CALL ");
        printOp(code->u.assign.right);
    } else if (CODE_ADD == k || CODE_SUB == k || CODE_MUL == k || CODE_DIV == k) {
        printOp(code->u.binop.result);
        fprintf(dest_stream, " := ");
        printOp(code->u.binop.op1);
        if (CODE_ADD == k)
            fprintf(dest_stream, " + ");
        else if (CODE_SUB == k)
            fprintf(dest_stream, " - ");
        else if (CODE_MUL == k)
            fprintf(dest_stream, " * ");
        else if (CODE_DIV == k)
            fprintf(dest_stream, " / ");
        printOp(code->u.binop.op2);
    } else if (CODE_LABEL == k || CODE_FUNCTION == k) {
        if (CODE_LABEL == k)
            fprintf(dest_stream, "LABEL ");
        else
            fprintf(dest_stream, "FUNCTION ");
        printOp(code->u.monop.op);
        fprintf(dest_stream, " :");
    } else if (CODE_GOTO == k || CODE_RETURN == k || CODE_ARG == k || CODE_PARAM == k || CODE_READ == k ||
               CODE_WRITE == k) {
        if (CODE_GOTO == k)
            fprintf(dest_stream, "GOTO ");
        else if (CODE_RETURN == k)
            fprintf(dest_stream, "RETURN ");
        else if (CODE_ARG == k)
            fprintf(dest_stream, "ARG ");
        else if (CODE_PARAM == k)
            fprintf(dest_stream, "PARAM ");
        else if (CODE_READ == k)
            fprintf(dest_stream, "READ ");
        else
            fprintf(dest_stream, "WRITE ");
        printOp(code->u.monop.op);
    } else if (CODE_IFGOTO == k) {
        fprintf(dest_stream, "IF ");
        printOp(code->u.ifgoto.op1);
        fprintf(dest_stream, " ");
        printOp(code->u.ifgoto.relop);
        fprintf(dest_stream, " ");
        printOp(code->u.ifgoto.op2);
        fprintf(dest_stream, " GOTO ");
        printOp(code->u.ifgoto.dest);
    } else if (CODE_DEC == k) {
        fprintf(dest_stream, "DEC ");
        printOp(code->u.decop.op);
        fprintf(dest_stream, " %lld", code->u.decop.size->u.val);
    } else {
        fprintf(stderr, "Wrong Code Type!\n");
    }
    fprintf(dest_stream, "\n");
}

static void printOp(Operand* op)
{
    if (op == NULL) return;
    if (TRUE == DEBUG) printf("printOP\n");
    switch (op->kind) {
    case OP_VARIABLE:
        if (TRUE == op->isAddress) fprintf(dest_stream, "&");
        fprintf(dest_stream, "v%d", op->u.id);
        break;
    case OP_FUNCTION:
        fprintf(dest_stream, "%s", op->u.name);
        break;
    case OP_INT:
        fprintf(dest_stream, "#%lld", op->u.val);
        break;
    case OP_FLOAT:
        fprintf(dest_stream, "#%f", op->u.f);
        break;
    case OP_TEMP_VAR:
        if (TRUE == op->isAddress) fprintf(dest_stream, "*");
        fprintf(dest_stream, "t%d", op->u.id);
        break;
    case OP_LABEL:
        fprintf(dest_stream, "L%d", op->u.id);
        break;
    case OP_RELOP:
        switch (op->u.id) {
        case EQ:
            fprintf(dest_stream, "==");
            break;
        case LT:
            fprintf(dest_stream, "<");
            break;
        case GT:
            fprintf(dest_stream, ">");
            break;
        case NE:
            fprintf(dest_stream, "!=");
            break;
        case GE:
            fprintf(dest_stream, ">=");
            break;
        case LE:
            fprintf(dest_stream, "<=");
            break;
        default:
            fprintf(stderr, "Wrong Relop!\n");
            break;
        }
        break;
    default:
        fprintf(stderr, "Wrong OP TYPE!\n");
        break;
    }
}

static void addCode(InterCode* code)
{
    if (code == NULL || now == NULL) return;
    now->next = code;
    code->prev = now;
    InterCode* end = code;
    while (end->next != NULL) end = end->next;
    now = end;
}

static void removeCode(InterCode* code)
{
    if (code == NULL || code == interhead) return;
    if (code->prev != NULL) code->prev->next = code->next;
    if (code->next != NULL) code->next->prev = code->prev;
    if (now == code) now = code->prev;
    free(code);
}

static int getSize(Type* type)
{
    if (NULL == type) return 0;
    if (BASIC == type->kind)
        return 4;
    else if (ARRAY == type->kind)
        return type->u.array.space * type->u.array.size;
    else if (STRUCTURE == type->kind) {
        int size = 0;
        FieldList* field = type->u.structure;
        while (field != NULL && field->next != NULL) {
            field = field->next;
            size += getSize(field->type);
        }
        return size;
    } else {
        return 0;
    }
}

static int findFieldPos(Type* type, const char* name)
{
    if (NULL == type || NULL == name || type->kind != STRUCTURE || type->u.structure == NULL) {
        return 0;
    }
    FieldList* field = type->u.structure;
    int pos = 0;
    while (field->next != NULL) {
        field = field->next;
        if (strcmp(field->name, name) == 0) {
            return pos;
        }
        pos += getSize(field->type);
    }
    return 0;
}

static Type* findFieldID(Type* type, const char* name)
{
    if (NULL == type || NULL == name || type->kind != STRUCTURE || type->u.structure == NULL) return NULL;
    FieldList* field = type->u.structure->next;
    while (field != NULL) {
        if (strcmp(field->name, name) == 0) {
            return field->type;
        }
        field = field->next;
    }
    return NULL;
}

static int getRelop(Node* node)
{
    const char* rel_s = node->data.str;
    if (strcmp(rel_s, "EQ") == 0)
        return EQ;
    else if (strcmp(rel_s, "LT") == 0)
        return LT;
    else if (strcmp(rel_s, "GT") == 0)
        return GT;
    else if (strcmp(rel_s, "NE") == 0)
        return NE;
    else if (strcmp(rel_s, "GE") == 0)
        return GE;
    else if (strcmp(rel_s, "LE") == 0)
        return LE;
    else
        return EQ;
}

static Operand* initLabel(void)
{
    Operand* label = initOP(OP_LABEL);
    label->u.id = label_id++;
    return label;
}

static Operand* initTempVar(void)
{
    Operand* temp_var = initOP(OP_TEMP_VAR);
    temp_var->u.id = temp_var_id++;
    temp_var->type = &Type_int;
    return temp_var;
}

static Operand* initVar(HashNode* hashnode)
{
    Operand* var = initOP(OP_VARIABLE);
    if (hashnode->id < 0) {
        var->u.id = var_id++;
        hashnode->id = var->u.id;
    } else {
        var->u.id = hashnode->id;
    }
    var->type = hashnode->type;

    // 函数参数传的就是地址，不需要取址符&
    if (hashnode->type != NULL &&
        (ARRAY == hashnode->type->kind || STRUCTURE == hashnode->type->kind) &&
        FALSE == hashnode->is_param) {
        var->isAddress = TRUE;
    } else {
        var->isAddress = FALSE;
    }

    return var;
}

/* ==================== Peephole & CFG Optimizer ==================== */

static int sameOperand(Operand* a, Operand* b)
{
    if (a == NULL || b == NULL) return FALSE;
    if (a->kind != b->kind || a->isAddress != b->isAddress) return FALSE;
    switch (a->kind) {
    case OP_INT:
        return a->u.val == b->u.val;
    case OP_FLOAT:
        return a->u.f == b->u.f;
    case OP_VARIABLE:
    case OP_TEMP_VAR:
    case OP_LABEL:
    case OP_RELOP:
        return a->u.id == b->u.id;
    case OP_FUNCTION:
        return a->u.name != NULL && b->u.name != NULL && strcmp(a->u.name, b->u.name) == 0;
    default:
        return FALSE;
    }
}

static int evalRelop(int rel, long long a, long long b)
{
    switch (rel) {
    case EQ: return a == b;
    case NE: return a != b;
    case LT: return a < b;
    case LE: return a <= b;
    case GT: return a > b;
    case GE: return a >= b;
    default: return FALSE;
    }
}

static void replaceLabelTargets(int old_label, int new_label)
{
    for (InterCode* c = interhead->next; c != NULL; c = c->next) {
        if (c->kind == CODE_GOTO && c->u.monop.op->kind == OP_LABEL && c->u.monop.op->u.id == old_label) {
            c->u.monop.op = initOPid(OP_LABEL, new_label);
        } else if (c->kind == CODE_IFGOTO && c->u.ifgoto.dest->kind == OP_LABEL &&
                   c->u.ifgoto.dest->u.id == old_label) {
            c->u.ifgoto.dest = initOPid(OP_LABEL, new_label);
        }
    }
}

static int substituteTempInCode(InterCode* c, int tid, Operand* replacement)
{
    int replaced = FALSE;
    if (c == NULL) return FALSE;

    if (c->kind == CODE_ASSIGN) {
        if (c->u.assign.right->kind == OP_TEMP_VAR && !c->u.assign.right->isAddress &&
            c->u.assign.right->u.id == tid) {
            c->u.assign.right = replacement;
            replaced = TRUE;
        }
    } else if (c->kind == CODE_ADD || c->kind == CODE_SUB || c->kind == CODE_MUL || c->kind == CODE_DIV) {
        if (c->u.binop.op1->kind == OP_TEMP_VAR && !c->u.binop.op1->isAddress &&
            c->u.binop.op1->u.id == tid) {
            c->u.binop.op1 = replacement;
            replaced = TRUE;
        }
        if (c->u.binop.op2->kind == OP_TEMP_VAR && !c->u.binop.op2->isAddress &&
            c->u.binop.op2->u.id == tid) {
            c->u.binop.op2 = replacement;
            replaced = TRUE;
        }
    } else if (c->kind == CODE_IFGOTO) {
        if (c->u.ifgoto.op1->kind == OP_TEMP_VAR && !c->u.ifgoto.op1->isAddress &&
            c->u.ifgoto.op1->u.id == tid) {
            c->u.ifgoto.op1 = replacement;
            replaced = TRUE;
        }
        if (c->u.ifgoto.op2->kind == OP_TEMP_VAR && !c->u.ifgoto.op2->isAddress &&
            c->u.ifgoto.op2->u.id == tid) {
            c->u.ifgoto.op2 = replacement;
            replaced = TRUE;
        }
    } else if (c->kind == CODE_RETURN || c->kind == CODE_ARG || c->kind == CODE_WRITE) {
        if (c->u.monop.op->kind == OP_TEMP_VAR && !c->u.monop.op->isAddress &&
            c->u.monop.op->u.id == tid) {
            c->u.monop.op = replacement;
            replaced = TRUE;
        }
    }
    return replaced;
}

static void recordTempUse(Operand* op, int* temp_uses, int* temp_addr_uses)
{
    if (op != NULL && op->kind == OP_TEMP_VAR && op->u.id >= 0 && op->u.id < temp_var_id) {
        temp_uses[op->u.id]++;
        if (op->isAddress) temp_addr_uses[op->u.id]++;
    }
}

static void optimize(void)
{
    if (interhead == NULL || interhead->next == NULL) return;

    int* label_refs = (int*)calloc((size_t)(label_id + 1), sizeof(int));
    int* temp_defs = (int*)calloc((size_t)(temp_var_id + 1), sizeof(int));
    int* temp_uses = (int*)calloc((size_t)(temp_var_id + 1), sizeof(int));
    int* temp_addr_uses = (int*)calloc((size_t)(temp_var_id + 1), sizeof(int));
    if (!label_refs || !temp_defs || !temp_uses || !temp_addr_uses) {
        free(label_refs);
        free(temp_defs);
        free(temp_uses);
        free(temp_addr_uses);
        return;
    }

    int changed = TRUE;
    for (int pass = 0; pass < 16 && changed; pass++) {
        changed = FALSE;

        /* Pass A: Constant folding, algebraic identities, branch inversion & unreachable code */
        InterCode* cur = interhead->next;
        while (cur != NULL) {
            InterCode* nxt = cur->next;

            /* 1. Arithmetic constant folding & algebraic simplification */
            if (cur->kind == CODE_ADD || cur->kind == CODE_SUB ||
                cur->kind == CODE_MUL || cur->kind == CODE_DIV) {
                Operand* res = cur->u.binop.result;
                Operand* op1 = cur->u.binop.op1;
                Operand* op2 = cur->u.binop.op2;

                if (op1->kind == OP_INT && op2->kind == OP_INT) {
                    long long a = op1->u.val;
                    long long b = op2->u.val;
                    int can_fold = FALSE;
                    long long folded = 0;

                    if (cur->kind == CODE_ADD) {
                        folded = a + b;
                        can_fold = (folded >= INT_MIN && folded <= INT_MAX);
                    } else if (cur->kind == CODE_SUB) {
                        folded = a - b;
                        can_fold = (folded >= INT_MIN && folded <= INT_MAX);
                    } else if (cur->kind == CODE_MUL) {
                        if (a == 0 || b == 0) {
                            folded = 0;
                            can_fold = TRUE;
                        } else if (a >= INT_MIN && a <= INT_MAX && b >= INT_MIN && b <= INT_MAX) {
                            folded = a * b;
                            can_fold = (folded >= INT_MIN && folded <= INT_MAX);
                        }
                    } else if (cur->kind == CODE_DIV) {
                        /* Only fold non-negative division so C truncation and Python2 irsim floor agree */
                        if (a >= 0 && b > 0) {
                            folded = a / b;
                            can_fold = TRUE;
                        }
                    }

                    if (can_fold) {
                        cur->kind = CODE_ASSIGN;
                        cur->u.assign.left = res;
                        cur->u.assign.right = initOPval(folded);
                        changed = TRUE;
                        cur = nxt;
                        continue;
                    }
                } else if (cur->kind == CODE_ADD && op2->kind == OP_INT && op2->u.val == 0) {
                    cur->kind = CODE_ASSIGN;
                    cur->u.assign.left = res;
                    cur->u.assign.right = op1;
                    changed = TRUE;
                } else if (cur->kind == CODE_ADD && op1->kind == OP_INT && op1->u.val == 0) {
                    cur->kind = CODE_ASSIGN;
                    cur->u.assign.left = res;
                    cur->u.assign.right = op2;
                    changed = TRUE;
                } else if (cur->kind == CODE_SUB && op2->kind == OP_INT && op2->u.val == 0) {
                    cur->kind = CODE_ASSIGN;
                    cur->u.assign.left = res;
                    cur->u.assign.right = op1;
                    changed = TRUE;
                } else if (cur->kind == CODE_SUB && sameOperand(op1, op2) && !op1->isAddress) {
                    cur->kind = CODE_ASSIGN;
                    cur->u.assign.left = res;
                    cur->u.assign.right = initOPval(0);
                    changed = TRUE;
                } else if (cur->kind == CODE_MUL && op2->kind == OP_INT && op2->u.val == 1) {
                    cur->kind = CODE_ASSIGN;
                    cur->u.assign.left = res;
                    cur->u.assign.right = op1;
                    changed = TRUE;
                } else if (cur->kind == CODE_MUL && op1->kind == OP_INT && op1->u.val == 1) {
                    cur->kind = CODE_ASSIGN;
                    cur->u.assign.left = res;
                    cur->u.assign.right = op2;
                    changed = TRUE;
                } else if (cur->kind == CODE_MUL && op2->kind == OP_INT && op2->u.val == 0 && !op1->isAddress) {
                    cur->kind = CODE_ASSIGN;
                    cur->u.assign.left = res;
                    cur->u.assign.right = initOPval(0);
                    changed = TRUE;
                } else if (cur->kind == CODE_MUL && op1->kind == OP_INT && op1->u.val == 0 && !op2->isAddress) {
                    cur->kind = CODE_ASSIGN;
                    cur->u.assign.left = res;
                    cur->u.assign.right = initOPval(0);
                    changed = TRUE;
                } else if (cur->kind == CODE_DIV && op2->kind == OP_INT && op2->u.val == 1) {
                    cur->kind = CODE_ASSIGN;
                    cur->u.assign.left = res;
                    cur->u.assign.right = op1;
                    changed = TRUE;
                }
            }

            /* 2. Remove pure self-assignment (x := x) */
            if (cur->kind == CODE_ASSIGN && !cur->u.assign.left->isAddress &&
                sameOperand(cur->u.assign.left, cur->u.assign.right)) {
                removeCode(cur);
                changed = TRUE;
                cur = nxt;
                continue;
            }

            /* 3. Constant branch folding on IFGOTO */
            if (cur->kind == CODE_IFGOTO && cur->u.ifgoto.op1->kind == OP_INT &&
                cur->u.ifgoto.op2->kind == OP_INT) {
                int taken = evalRelop(cur->u.ifgoto.relop->u.id,
                                      cur->u.ifgoto.op1->u.val,
                                      cur->u.ifgoto.op2->u.val);
                if (taken) {
                    Operand* dest = cur->u.ifgoto.dest;
                    cur->kind = CODE_GOTO;
                    cur->u.monop.op = dest;
                } else {
                    removeCode(cur);
                }
                changed = TRUE;
                cur = nxt;
                continue;
            }

            /* 4. Invert IFGOTO + GOTO + LABEL -> single IFGOTO */
            if (cur->kind == CODE_IFGOTO && nxt != NULL && nxt->kind == CODE_GOTO &&
                nxt->next != NULL && nxt->next->kind == CODE_LABEL &&
                sameOperand(cur->u.ifgoto.dest, nxt->next->u.monop.op)) {
                cur->u.ifgoto.relop = initOPid(OP_RELOP, revRel(cur->u.ifgoto.relop->u.id));
                cur->u.ifgoto.dest = nxt->u.monop.op;
                removeCode(nxt);
                changed = TRUE;
                cur = cur->next;
                continue;
            }

            /* 5. Remove fallthrough GOTO L immediately before LABEL L */
            if (cur->kind == CODE_GOTO && nxt != NULL && nxt->kind == CODE_LABEL &&
                sameOperand(cur->u.monop.op, nxt->u.monop.op)) {
                removeCode(cur);
                changed = TRUE;
                cur = nxt;
                continue;
            }

            /* 6. Merge adjacent labels (LABEL L1; LABEL L2 -> rewrite L2 to L1) */
            if (cur->kind == CODE_LABEL && nxt != NULL && nxt->kind == CODE_LABEL) {
                int keep_id = cur->u.monop.op->u.id;
                int drop_id = nxt->u.monop.op->u.id;
                if (keep_id != drop_id) {
                    replaceLabelTargets(drop_id, keep_id);
                }
                removeCode(nxt);
                changed = TRUE;
                continue;
            }

            /* 7. Jump threading: LABEL L1 followed directly by GOTO L2 (L1 != L2) */
            if (cur->kind == CODE_LABEL && nxt != NULL && nxt->kind == CODE_GOTO &&
                cur->u.monop.op->u.id != nxt->u.monop.op->u.id) {
                int from_id = cur->u.monop.op->u.id;
                int to_id = nxt->u.monop.op->u.id;
                /* Check if any jump actually targets from_id before rewriting */
                int found = FALSE;
                for (InterCode* scan = interhead->next; scan != NULL; scan = scan->next) {
                    if ((scan->kind == CODE_GOTO && scan->u.monop.op->u.id == from_id) ||
                        (scan->kind == CODE_IFGOTO && scan->u.ifgoto.dest->u.id == from_id)) {
                        found = TRUE;
                        break;
                    }
                }
                if (found) {
                    replaceLabelTargets(from_id, to_id);
                    changed = TRUE;
                }
            }

            /* 8. Delete unreachable instructions after GOTO or RETURN until LABEL/FUNCTION */
            if (cur->kind == CODE_GOTO || cur->kind == CODE_RETURN) {
                while (cur->next != NULL && cur->next->kind != CODE_LABEL &&
                       cur->next->kind != CODE_FUNCTION) {
                    removeCode(cur->next);
                    changed = TRUE;
                }
                cur = cur->next;
                continue;
            }

            cur = nxt;
        }

        /* Pass B: Recompute label & temp reference counts */
        memset(label_refs, 0, (size_t)(label_id + 1) * sizeof(int));
        memset(temp_defs, 0, (size_t)(temp_var_id + 1) * sizeof(int));
        memset(temp_uses, 0, (size_t)(temp_var_id + 1) * sizeof(int));
        memset(temp_addr_uses, 0, (size_t)(temp_var_id + 1) * sizeof(int));

        for (InterCode* c = interhead->next; c != NULL; c = c->next) {
            if (c->kind == CODE_ASSIGN) {
                Operand* l = c->u.assign.left;
                Operand* r = c->u.assign.right;
                if (l->kind == OP_TEMP_VAR && l->u.id >= 0 && l->u.id < temp_var_id) {
                    if (l->isAddress) {
                        temp_uses[l->u.id]++;
                        temp_addr_uses[l->u.id]++;
                    } else {
                        temp_defs[l->u.id]++;
                    }
                }
                recordTempUse(r, temp_uses, temp_addr_uses);
            } else if (c->kind == CODE_ADD || c->kind == CODE_SUB ||
                       c->kind == CODE_MUL || c->kind == CODE_DIV) {
                Operand* res = c->u.binop.result;
                if (res->kind == OP_TEMP_VAR && !res->isAddress &&
                    res->u.id >= 0 && res->u.id < temp_var_id) {
                    temp_defs[res->u.id]++;
                }
                recordTempUse(c->u.binop.op1, temp_uses, temp_addr_uses);
                recordTempUse(c->u.binop.op2, temp_uses, temp_addr_uses);
            } else if (c->kind == CODE_IFGOTO) {
                recordTempUse(c->u.ifgoto.op1, temp_uses, temp_addr_uses);
                recordTempUse(c->u.ifgoto.op2, temp_uses, temp_addr_uses);
                if (c->u.ifgoto.dest->kind == OP_LABEL && c->u.ifgoto.dest->u.id >= 0 &&
                    c->u.ifgoto.dest->u.id < label_id) {
                    label_refs[c->u.ifgoto.dest->u.id]++;
                }
            } else if (c->kind == CODE_GOTO) {
                if (c->u.monop.op->kind == OP_LABEL && c->u.monop.op->u.id >= 0 &&
                    c->u.monop.op->u.id < label_id) {
                    label_refs[c->u.monop.op->u.id]++;
                }
            } else if (c->kind == CODE_RETURN || c->kind == CODE_ARG || c->kind == CODE_WRITE) {
                recordTempUse(c->u.monop.op, temp_uses, temp_addr_uses);
            } else if (c->kind == CODE_READ || c->kind == CODE_PARAM) {
                Operand* op = c->u.monop.op;
                if (op->kind == OP_TEMP_VAR && !op->isAddress &&
                    op->u.id >= 0 && op->u.id < temp_var_id) {
                    temp_defs[op->u.id]++;
                }
            }
        }

        /* Pass C: Unreferenced labels, dead pure temps, constant propagation, and temp fusion */
        cur = interhead->next;
        while (cur != NULL) {
            InterCode* nxt = cur->next;

            /* 1. Delete unreferenced LABEL */
            if (cur->kind == CODE_LABEL && cur->u.monop.op->u.id >= 0 &&
                cur->u.monop.op->u.id < label_id && label_refs[cur->u.monop.op->u.id] == 0) {
                removeCode(cur);
                changed = TRUE;
                cur = nxt;
                continue;
            }

            /* 2. Delete dead pure temp definitions (0 uses) */
            if (cur->kind == CODE_ASSIGN && cur->u.assign.left->kind == OP_TEMP_VAR &&
                !cur->u.assign.left->isAddress && cur->u.assign.right->kind != OP_FUNCTION &&
                !cur->u.assign.right->isAddress &&
                temp_uses[cur->u.assign.left->u.id] == 0) {
                removeCode(cur);
                changed = TRUE;
                cur = nxt;
                continue;
            }
            if ((cur->kind == CODE_ADD || cur->kind == CODE_SUB || cur->kind == CODE_MUL) &&
                cur->u.binop.result->kind == OP_TEMP_VAR && !cur->u.binop.result->isAddress &&
                !cur->u.binop.op1->isAddress && !cur->u.binop.op2->isAddress &&
                temp_uses[cur->u.binop.result->u.id] == 0) {
                removeCode(cur);
                changed = TRUE;
                cur = nxt;
                continue;
            }

            /* 3. Single-definition constant propagation: tK := #c -> substitute #c everywhere */
            if (cur->kind == CODE_ASSIGN && cur->u.assign.left->kind == OP_TEMP_VAR &&
                !cur->u.assign.left->isAddress && cur->u.assign.right->kind == OP_INT) {
                int tid = cur->u.assign.left->u.id;
                if (temp_defs[tid] == 1 && temp_addr_uses[tid] == 0) {
                    Operand* cval = cur->u.assign.right;
                    for (InterCode* s = interhead->next; s != NULL; s = s->next) {
                        if (s != cur) {
                            substituteTempInCode(s, tid, cval);
                        }
                    }
                    removeCode(cur);
                    changed = TRUE;
                    cur = nxt;
                    continue;
                }
            }

            /* 4. Immediate adjacent single-use copy propagation: tK := rhs; <use tK> */
            if (cur->kind == CODE_ASSIGN && cur->u.assign.left->kind == OP_TEMP_VAR &&
                !cur->u.assign.left->isAddress && cur->u.assign.right->kind != OP_FUNCTION &&
                nxt != NULL) {
                int tid = cur->u.assign.left->u.id;
                if (temp_defs[tid] == 1 && temp_uses[tid] == 1 && temp_addr_uses[tid] == 0) {
                    if (substituteTempInCode(nxt, tid, cur->u.assign.right)) {
                        removeCode(cur);
                        changed = TRUE;
                        cur = nxt;
                        continue;
                    }
                }
            }

            /* 5. Temp-result fusion: tK := expr; dest := tK -> dest := expr */
            if (nxt != NULL && nxt->kind == CODE_ASSIGN &&
                nxt->u.assign.right->kind == OP_TEMP_VAR && !nxt->u.assign.right->isAddress &&
                (nxt->u.assign.left->kind == OP_VARIABLE || nxt->u.assign.left->kind == OP_TEMP_VAR) &&
                !nxt->u.assign.left->isAddress) {
                int tid = nxt->u.assign.right->u.id;
                if (temp_defs[tid] == 1 && temp_uses[tid] == 1 && temp_addr_uses[tid] == 0) {
                    Operand* dest = nxt->u.assign.left;
                    int fused = FALSE;
                    if (cur->kind == CODE_ASSIGN && cur->u.assign.left->kind == OP_TEMP_VAR &&
                        !cur->u.assign.left->isAddress && cur->u.assign.left->u.id == tid) {
                        cur->u.assign.left = dest;
                        fused = TRUE;
                    } else if ((cur->kind == CODE_ADD || cur->kind == CODE_SUB ||
                                cur->kind == CODE_MUL || cur->kind == CODE_DIV) &&
                               cur->u.binop.result->kind == OP_TEMP_VAR &&
                               !cur->u.binop.result->isAddress &&
                               cur->u.binop.result->u.id == tid) {
                        cur->u.binop.result = dest;
                        fused = TRUE;
                    } else if (cur->kind == CODE_READ && cur->u.monop.op->kind == OP_TEMP_VAR &&
                               !cur->u.monop.op->isAddress && cur->u.monop.op->u.id == tid) {
                        cur->u.monop.op = dest;
                        fused = TRUE;
                    }
                    if (fused) {
                        removeCode(nxt);
                        changed = TRUE;
                        cur = cur->next;
                        continue;
                    }
                }
            }

            cur = nxt;
        }
    }

    free(label_refs);
    free(temp_defs);
    free(temp_uses);
    free(temp_addr_uses);
}
