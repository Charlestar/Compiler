#include "semantic.h"

#include <stdint.h>

#define DEBUG FALSE
#define EQ_CACHE_SIZE 4096
#define MAX_VISIT_DEPTH 256

// 指示当前处理的是不是结构体，使用数组以支持嵌套结构体
static int isStruct[MAX_DEPTH];
static FuncRecord* func_head = NULL;
static int semantic_errs = 0;

// 结构等价缓存与递归访问栈，避免复杂/循环结构体比较超时
typedef struct TypePair_ {
    Type* a;
    Type* b;
    int valid;
} TypePair;

static TypePair eq_cache[EQ_CACHE_SIZE];
static Type* visit_l[MAX_VISIT_DEPTH];
static Type* visit_r[MAX_VISIT_DEPTH];
static int visit_top = 0;

static void Program(Node* node);
static void ExtDefList(Node* node);
static void ExtDef(Node* node);
static void ExtDecList(Type* type, Node* node);
static Type* Specifier(Node* node);
static Type* StructSpecifier(Node* node);
static const char* VarDec(HashNode* hash, Node* node);
static HashNode* FunDec(Type* return_type, Node* fun_dec);
static FieldList* VarList(Node* node);
static void ParamDec(Node* param_dec);
static void CompSt(Node* node, Type* return_type);
static void StmtList(Node* node, Type* return_type);
static void Stmt(Node* node, Type* return_type);
static FieldList* DefList(Node* node);
static void Def(Node* node);
static void DecList(Type* type, Node* node);
static void Dec(Type* type, Node* node);
static Type* Exp(Node* node);

static void errorHandler(int error_code, int line, const char* msg);
static Type* findFieldID(Type* type, const char* name);
static int checkFuncCall(HashNode* func, Node* args);
static int checkType(Type* l, Type* r);
static int checkField(FieldList* field1, FieldList* field2);
static int checkFuncDEF(void);
static int checkAllow(HashNode* node, int line);
static int checkStructType(HashNode* hashnode);
static FuncRecord* initFuncRecord(const char* name, int line, int defined);
static void addFuncRecord(const char* name, int line, int defined);
static void freeFuncRecords(void);

static size_t pairHash(Type* a, Type* b)
{
    uintptr_t x = (uintptr_t)a;
    uintptr_t y = (uintptr_t)b;
    if (x > y) {
        uintptr_t tmp = x;
        x = y;
        y = tmp;
    }
    return (size_t)(((x >> 4) * 2654435761u ^ (y >> 4) * 40503u) & (EQ_CACHE_SIZE - 1));
}

static int eqCacheLookup(Type* a, Type* b)
{
    size_t idx = pairHash(a, b);
    for (int step = 0; step < 8; step++) {
        size_t slot = (idx + (size_t)step) & (EQ_CACHE_SIZE - 1);
        if (!eq_cache[slot].valid) return FALSE;
        if ((eq_cache[slot].a == a && eq_cache[slot].b == b) ||
            (eq_cache[slot].a == b && eq_cache[slot].b == a)) {
            return TRUE;
        }
    }
    return FALSE;
}

static void eqCacheInsert(Type* a, Type* b)
{
    size_t idx = pairHash(a, b);
    for (int step = 0; step < 8; step++) {
        size_t slot = (idx + (size_t)step) & (EQ_CACHE_SIZE - 1);
        if (!eq_cache[slot].valid ||
            (eq_cache[slot].a == a && eq_cache[slot].b == b) ||
            (eq_cache[slot].a == b && eq_cache[slot].b == a)) {
            eq_cache[slot].a = a;
            eq_cache[slot].b = b;
            eq_cache[slot].valid = TRUE;
            return;
        }
    }
    eq_cache[idx].a = a;
    eq_cache[idx].b = b;
    eq_cache[idx].valid = TRUE;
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
    if (NULL == type) {
        if (2 == node->prod_id) {
            CompSt(node->children[2], NULL);
        }
        return;
    }
    if (2 == node->prod_id) {  // Specifier FunDec CompSt
        HashNode* func = FunDec(type, node->children[1]);
        if (NULL == func) {
            delField(depth + 1);
            return;
        }
        func->type->u.function.status = DEF;
        addFuncRecord(func->name, node->line, TRUE);
        int inserted = FALSE;
        if (TRUE == checkAllow(func, node->line)) {
            insertSymbol(func);
            inserted = TRUE;
        }
        CompSt(node->children[2], func->type->u.function.return_type);
        if (!inserted) {
            free(func);
        }
    } else if (3 == node->prod_id) {  // Specifier FunDec ";"
        HashNode* func = FunDec(type, node->children[1]);
        // 因为函数的参数还存在depth+1的栈上，对于函数声明，要清空这些内容
        delField(depth + 1);
        if (NULL == func) return;
        func->type->u.function.status = DEC;
        addFuncRecord(func->name, node->line, FALSE);
        if (TRUE == checkAllow(func, node->line)) {
            insertSymbol(func);
        } else {
            free(func);
        }
    } else if (1 == node->prod_id) {
        // 插入结构体的操作在StructSpecifier中完成
        return;
    } else if (0 == node->prod_id) {
        ExtDecList(type, node->children[1]);
    } else {
        errorHandler(UNHANDLED, node->line, "Invalid ExtDef production");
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
    while (NULL != ext_dec_list) {
        HashNode* hash = initSymbol(NULL, type, depth);
        VarDec(hash, ext_dec_list->children[0]);
        if (TRUE == checkAllow(hash, ext_dec_list->line)) {
            insertSymbol(hash);
        } else {
            free(hash);
        }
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
    } else {  // 结构体类型
        return StructSpecifier(node->children[0]);
    }
}

// 将结构体名也作为符号插入符号表以统一检测错误类型16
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
            if (NULL != findSymbol(structure->name)) {
                errorHandler(REDEFINED_STRUCT, node->line, structure->name);
                return NULL;
            } else {
                // 这里depth为0，即默认结构体名都是全局的
                HashNode* struct_type = initSymbol(structure->name, type, 0);
                if (TRUE == DEBUG) printf("%s\n", struct_type->name);
                insertSymbol(struct_type);
            }
        }
        // 对于匿名结构体，不需要插入符号表
        return type;
    } else {  // STRUCT Tag
        const char* name = node->children[1]->children[0]->data.str;
        HashNode* struct_type = findSymbol(name);
        if (NULL == struct_type || STRUCTURE != struct_type->type->kind ||
            FALSE == checkStructType(struct_type)) {
            errorHandler(UNDEFINED_STRUCT, node->line, name);
            return NULL;
        }
        return struct_type->type;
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
        return hash->name;
    } else {
        Type* arr = allocType(ARRAY);
        arr->u.array.size = (int)node->children[2]->data.i;
        arr->u.array.elem = hash->type;
        if (hash->type == NULL || hash->type->kind != ARRAY) {
            arr->u.array.dim = 1;
        } else {
            arr->u.array.dim = hash->type->u.array.dim + 1;
        }
        arr->u.array.space = 0;
        hash->type = arr;
        return VarDec(hash, node->children[0]);
    }
}

/*
FunDec : ID ( VarList )     0
       | ID ( )             1
*/
static HashNode* FunDec(Type* return_type, Node* node)
{
    if (NULL == node) return NULL;
    if (TRUE == DEBUG) printf("FunDec\n");
    Type* type = allocType(FUNCTION);
    type->u.function.return_type = return_type;
    HashNode* hash = initSymbol(node->children[0]->data.str, type, depth);
    if (1 == node->prod_id) {  // ID ( )
        type->u.function.params = NULL;
    } else {  // ID ( VarList )
        depth += 1;
        type->u.function.params = VarList(node->children[2]);
        depth -= 1;
        // 让CompSt的操作更加统一
    }
    return hash;
}

/*
VarList : ParamDec , VarList
        | ParamDec
*/
static FieldList* VarList(Node* node)
{
    if (TRUE == DEBUG) printf("VarList\n");
    Node* var_list = node;
    while (var_list != NULL) {
        ParamDec(var_list->children[0]);
        var_list = var_list->children[2];
    }
    return conv2FieldList(depth);
}

/*
ParamDec : Specifier VarDec
*/
static void ParamDec(Node* node)
{
    if (NULL == node) return;
    if (TRUE == DEBUG) printf("ParamDec\n");
    Type* type = Specifier(node->children[0]);
    if (NULL == type) return;
    HashNode* hash = initSymbol(NULL, type, depth);
    VarDec(hash, node->children[1]);
    if (checkAllow(hash, node->line) == TRUE) {
        insertSymbol(hash);
    } else {
        free(hash);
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
    if (TRUE == DEBUG) printf("exit StmtList\n");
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
        Type* type = Exp(node->children[1]);
        if (NULL == return_type || NULL == type) return;
        if (checkType(type, return_type) == FALSE) {
            errorHandler(RETURN_TYPE_MISS, node->line, NULL);
        }
    } else if (3 == node->prod_id) {  // IF ( Exp ) Stmt
        Type* type = Exp(node->children[2]);
        if (NULL != type && (type->kind != BASIC || type->u.basic != INT)) {
            errorHandler(OP_TYPE_MISS, node->children[2]->line, NULL);
        }
        Stmt(node->children[4], return_type);
    } else if (4 == node->prod_id) {  // IF ( Exp ) Stmt ELSE Stmt
        Type* type = Exp(node->children[2]);
        if (NULL != type && (type->kind != BASIC || type->u.basic != INT)) {
            errorHandler(OP_TYPE_MISS, node->children[2]->line, NULL);
        }
        Stmt(node->children[4], return_type);
        Stmt(node->children[6], return_type);
    } else if (5 == node->prod_id) {  // WHILE ( Exp ) Stmt
        Type* type = Exp(node->children[2]);
        if (NULL != type && (type->kind != BASIC || type->u.basic != INT)) {
            errorHandler(OP_TYPE_MISS, node->children[2]->line, NULL);
        }
        Stmt(node->children[4], return_type);
    } else {
        errorHandler(UNHANDLED, node->line, "Wrong Stmt prod_id");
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

    if (checkAllow(hash, node->line) == TRUE) {
        insertSymbol(hash);
        if (1 == node->prod_id) {
            if (TRUE == isStruct[depth]) {
                errorHandler(STRUCT_FIELD_ERR, node->line, hash->name);
            } else {
                Type* exp_type = Exp(node->children[2]);
                if (NULL != exp_type && FALSE == checkType(hash->type, exp_type)) {
                    errorHandler(ASSIGN_TYPE_MISS, node->line, NULL);
                }
            }
        }
    } else {
        if (1 == node->prod_id && FALSE == isStruct[depth]) {
            Exp(node->children[2]);
        }
        free(hash);
    }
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
static Type* Exp(Node* node)
{
    if (TRUE == DEBUG) printf("Exp\n");
    if (NULL == node) return NULL;
    if (16 == node->prod_id) {  // INT
        return &Type_int;
    } else if (17 == node->prod_id) {  // FLOAT
        return &Type_float;
    } else if (15 == node->prod_id) {  // ID
        const char* id_name = node->children[0]->data.str;
        HashNode* id = findSymbol(id_name);
        if (NULL == id || FUNCTION == id->type->kind || TRUE == checkStructType(id)) {
            errorHandler(UNDEFINED_VAR, node->line, id_name);
            return NULL;
        }
        return id->type;
    } else if (11 == node->prod_id || 12 == node->prod_id) {  // 函数调用
        const char* id_name = node->children[0]->data.str;
        HashNode* id = findSymbol(id_name);
        if (NULL == id) {
            errorHandler(UNDEFINED_FUNC, node->line, id_name);
            return NULL;
        }
        if (FUNCTION != id->type->kind) {
            errorHandler(NOT_FUNC, node->line, id_name);
            return NULL;
        }
        if (11 == node->prod_id) {  // ID ( Args )
            if (checkFuncCall(id, node->children[2]) == FALSE) {
                errorHandler(FUNC_PARAM_MISS, node->line, id_name);
            }
        } else {  // ID ( )
            if (id->type->u.function.params != NULL) {
                errorHandler(FUNC_PARAM_MISS, node->line, id_name);
            }
        }
        return id->type->u.function.return_type;
    } else if (8 == node->prod_id) {  // ( Exp )
        return Exp(node->children[1]);
    } else if (9 == node->prod_id) {  // - Exp
        Type* temp = Exp(node->children[1]);
        if (NULL == temp) return NULL;
        if (temp->kind != BASIC) {
            errorHandler(OP_TYPE_MISS, node->children[1]->line, NULL);
            return NULL;
        }
        return temp;
    } else if (10 == node->prod_id) {  // "!" Exp
        Type* temp = Exp(node->children[1]);
        if (NULL == temp) return NULL;
        if (temp->kind != BASIC || temp->u.basic != INT) {
            errorHandler(OP_TYPE_MISS, node->children[1]->line, NULL);
            return NULL;
        }
        return &Type_int;
    } else if (13 == node->prod_id) {  // Exp [ Exp ]
        Type* arr = Exp(node->children[0]);
        Type* index = Exp(node->children[2]);
        if (NULL == arr) return NULL;
        if (arr->kind != ARRAY) {
            const char* arr_name = "expression";
            Node* find_id = node->children[0];
            if (find_id != NULL && find_id->prod_id == 14 && find_id->children[2] != NULL) {
                arr_name = find_id->children[2]->data.str;
            } else {
                while (find_id != NULL && find_id->type != TYPE_ID) {
                    find_id = find_id->children[0];
                }
                if (find_id != NULL && find_id->type == TYPE_ID) {
                    arr_name = find_id->data.str;
                }
            }
            errorHandler(NOT_ARR, node->line, arr_name);
            return NULL;
        }
        if (NULL != index && (index->kind != BASIC || index->u.basic != INT)) {
            errorHandler(ARR_ACCESS_ERR, node->line, NULL);
        }
        return arr->u.array.elem;
    } else if (14 == node->prod_id) {  // Exp . ID
        Type* st = Exp(node->children[0]);
        if (st == NULL) return NULL;
        if (st->kind != STRUCTURE) {
            errorHandler(NOT_STRUCT, node->line, NULL);
            return NULL;
        }
        const char* id_name = node->children[2]->data.str;
        Type* field_type = findFieldID(st, id_name);
        if (field_type == NULL) {
            errorHandler(STRUCT_FIELD_MISS, node->line, id_name);
        }
        return field_type;
    } else if (0 == node->prod_id) {  // Exp = Exp
        // 左值检查，只有ID, Exp [ Exp ], Exp . ID可作为左值
        Node* left = node->children[0];
        if (15 != left->prod_id && 13 != left->prod_id && 14 != left->prod_id) {
            errorHandler(ASSIGN_LEFT_MISS, node->line, NULL);
            return NULL;
        }
        Type* l = Exp(node->children[0]);
        Type* r = Exp(node->children[2]);
        if (NULL != l && NULL != r && checkType(l, r) == FALSE) {
            errorHandler(ASSIGN_TYPE_MISS, node->line, NULL);
        }
        return NULL != l ? l : r;
    } else if (1 == node->prod_id || 2 == node->prod_id) {  // Exp && Exp, Exp || Exp
        Type* l = Exp(node->children[0]);
        Type* r = Exp(node->children[2]);
        if (NULL == l || NULL == r) return NULL;
        if (l->kind != BASIC || l->u.basic != INT || r->kind != BASIC || r->u.basic != INT) {
            errorHandler(OP_TYPE_MISS, node->children[2]->line, NULL);
            return NULL;
        }
        return &Type_int;
    } else if (3 == node->prod_id) {  // Exp RELOP Exp
        Type* l = Exp(node->children[0]);
        Type* r = Exp(node->children[2]);
        if (NULL == l || NULL == r) return NULL;
        if (l->kind != BASIC || r->kind != BASIC || l->u.basic != r->u.basic) {
            errorHandler(OP_TYPE_MISS, node->line, NULL);
            return NULL;
        }
        return &Type_int;
    } else {  // Exp +-*/ Exp
        Type* l = Exp(node->children[0]);
        Type* r = Exp(node->children[2]);
        if (NULL == l || NULL == r) {
            return NULL;
        }
        if (l->kind != BASIC || r->kind != BASIC || l->u.basic != r->u.basic) {
            errorHandler(OP_TYPE_MISS, node->line, NULL);
            return NULL;
        }
        return l;
    }
}

int analyseSemantic(Node* node)
{
    semantic_errs = 0;
    visit_top = 0;
    memset(isStruct, FALSE, sizeof(isStruct));
    memset(eq_cache, 0, sizeof(eq_cache));
    resetSymbolTable();
    initHashTable();

    func_head = initFuncRecord(NULL, 0, FALSE);
    Program(node);
    checkFuncDEF();

    freeFuncRecords();
    resetSymbolTable();
    return semantic_errs;
}

static void errorHandler(int error_code, int line, const char* msg)
{
    semantic_errs += 1;
    printf("Error type %d at Line %d: ", error_code, line);

    switch (error_code) {
    case UNDEFINED_VAR:
        printf("Undefined variable \"%s\".\n", msg);
        break;
    case UNDEFINED_FUNC:
        printf("Undefined function \"%s\".\n", msg);
        break;
    case REDEFINED_VAR:
        printf("Redefined variable \"%s\".\n", msg);
        break;
    case REDEFINED_FUNC:
        printf("Redefined function \"%s\".\n", msg);
        break;
    case ASSIGN_TYPE_MISS:
        printf("Type mismatched for assignment.\n");
        break;
    case ASSIGN_LEFT_MISS:
        printf("Assign a value to a right-hand-only expression.\n");
        break;
    case OP_TYPE_MISS:
        printf("Type mismatched for operands.\n");
        break;
    case RETURN_TYPE_MISS:
        printf("Type mismatched for return.\n");
        break;
    case FUNC_PARAM_MISS:
        printf("Function \"%s\" is not applicable for arguments you give.\n", msg);
        break;
    case NOT_ARR:
        printf("\"%s\" is not an array.\n", msg);
        break;
    case NOT_FUNC:
        printf("\"%s\" is not a function.\n", msg);
        break;
    case ARR_ACCESS_ERR:
        printf("Array index is not an integer.\n");
        break;
    case NOT_STRUCT:
        printf("Illegal use of \".\".\n");
        break;
    case STRUCT_FIELD_MISS:
        printf("Non-existent field \"%s\".\n", msg);
        break;
    case STRUCT_FIELD_ERR:
        printf("Incorrectly defined field \"%s\".\n", msg);
        break;
    case REDEFINED_STRUCT:
        printf("Duplicated name \"%s\".\n", msg);
        break;
    case UNDEFINED_STRUCT:
        printf("Undefined structure \"%s\".\n", msg);
        break;
    case FUNC_DEC_NO_DEF:
        printf("Function \"%s\" declared but not defined.\n", msg);
        break;
    case FUNC_DEC_MISS:
        printf("Inconsistent declaration of function \"%s\".\n", msg);
        break;
    default:
        printf("Unhandled Error: \"%s\".\n", msg ? msg : "");
        break;
    }
}

static Type* findFieldID(Type* type, const char* name)
{
    if (NULL == type || NULL == name) return NULL;
    if (type->kind != STRUCTURE || type->u.structure == NULL) return NULL;
    FieldList* field = type->u.structure->next;
    while (field != NULL) {
        if (strcmp(field->name, name) == 0) {
            return field->type;
        }
        field = field->next;
    }
    return NULL;
}

/*
Args : Exp "," Args
     | Exp
*/
static int checkFuncCall(HashNode* hashnode, Node* node)
{
    if (TRUE == DEBUG) printf("checking func call ...\n");
    if (NULL == hashnode || hashnode->type->kind != FUNCTION) return FALSE;
    FieldList* field = hashnode->type->u.function.params;
    Node* args = node;
    int match = TRUE;
    while (args != NULL) {
        Type* arg_type = Exp(args->children[0]);
        if (NULL == field) {
            match = FALSE;
        } else {
            if (NULL != arg_type && checkType(arg_type, field->type) == FALSE) {
                match = FALSE;
            }
            field = field->next;
        }
        args = args->children[2];
    }
    if (NULL != field) match = FALSE;
    return match;
}

static int checkType(Type* l, Type* r)
{
    if (DEBUG == TRUE) printf("checking type ...\n");
    if (NULL == l || NULL == r) return FALSE;
    if (l == r) return TRUE;
    if (l->kind != r->kind) return FALSE;
    if (BASIC == l->kind) {
        return l->u.basic == r->u.basic ? TRUE : FALSE;
    } else if (ARRAY == l->kind) {
        if (l->u.array.dim != r->u.array.dim) return FALSE;
        Type *templ = l, *tempr = r;
        while (templ->kind == ARRAY) templ = templ->u.array.elem;
        while (tempr->kind == ARRAY) tempr = tempr->u.array.elem;
        return checkType(templ, tempr);
    } else if (STRUCTURE == l->kind) {
        if (eqCacheLookup(l, r)) return TRUE;
        for (int i = 0; i < visit_top; i++) {
            if ((visit_l[i] == l && visit_r[i] == r) ||
                (visit_l[i] == r && visit_r[i] == l)) {
                return TRUE;
            }
        }
        if (visit_top >= MAX_VISIT_DEPTH) return FALSE;
        visit_l[visit_top] = l;
        visit_r[visit_top] = r;
        visit_top++;
        int eq = checkField(l->u.structure->next, r->u.structure->next);
        visit_top--;
        if (eq) {
            eqCacheInsert(l, r);
        }
        return eq;
    } else {
        return FALSE;
    }
}

static int checkField(FieldList* field1, FieldList* field2)
{
    if (TRUE == DEBUG) printf("checking field ...\n");
    FieldList* temp1 = field1;
    FieldList* temp2 = field2;
    while (temp1 != NULL && temp2 != NULL) {
        if (checkType(temp1->type, temp2->type) == FALSE) {
            return FALSE;
        }
        temp1 = temp1->next;
        temp2 = temp2->next;
    }
    if (temp1 != NULL || temp2 != NULL) return FALSE;
    return TRUE;
}

static FuncRecord* initFuncRecord(const char* name, int line, int defined)
{
    FuncRecord* record = (FuncRecord*)calloc(1, sizeof(FuncRecord));
    if (record == NULL) {
        perror("calloc");
        exit(EXIT_FAILURE);
    }
    record->name = name;
    record->line = line;
    record->defined = defined;
    record->next = NULL;
    return record;
}

static void addFuncRecord(const char* name, int line, int defined)
{
    FuncRecord* add = func_head;
    while (add->next != NULL) {
        add = add->next;
        if (strcmp(add->name, name) == 0) {
            if (FALSE == add->defined) add->defined = defined;
            return;
        }
    }
    add->next = initFuncRecord(name, line, defined);
}

static void freeFuncRecords(void)
{
    FuncRecord* cur = func_head;
    while (cur != NULL) {
        FuncRecord* next = cur->next;
        free(cur);
        cur = next;
    }
    func_head = NULL;
}

// 检查错误类型18：函数进行了声明但没有被定义
static int checkFuncDEF(void)
{
    FuncRecord* check = func_head;
    int ok = TRUE;
    while (check != NULL && check->next != NULL) {
        check = check->next;
        if (check->defined == FALSE) {
            errorHandler(FUNC_DEC_NO_DEF, check->line, check->name);
            ok = FALSE;
        }
    }
    return ok;
}

// 检查两个节点是否合法，包括同名检查和函数合法性检查
static int checkAllow(HashNode* hashnode, int line)
{
    if (TRUE == DEBUG) printf("checking allow ...\n");
    HashNode* exist = findSymbol(hashnode->name);
    if (NULL == exist) return TRUE;

    if (hashnode->depth != exist->depth) {
        if (hashnode->type->kind == FUNCTION) {
            errorHandler(REDEFINED_FUNC, line, hashnode->name);
            return FALSE;
        } else {
            if (TRUE == checkStructType(exist)) {
                errorHandler(REDEFINED_VAR, line, hashnode->name);
                return FALSE;
            }
            return TRUE;
        }
    } else {
        if ((hashnode->type->kind == FUNCTION) && (exist->type->kind == FUNCTION)) {
            if (hashnode->type->u.function.status == DEF && exist->type->u.function.status == DEF) {
                errorHandler(REDEFINED_FUNC, line, hashnode->name);
                return FALSE;
            }
            if (checkType(hashnode->type->u.function.return_type, exist->type->u.function.return_type) == FALSE) {
                errorHandler(FUNC_DEC_MISS, line, hashnode->name);
                return FALSE;
            }
            if (checkField(hashnode->type->u.function.params, exist->type->u.function.params) == FALSE) {
                errorHandler(FUNC_DEC_MISS, line, hashnode->name);
                return FALSE;
            }
            if (hashnode->type->u.function.status == DEC) {
                return FALSE;
            } else {
                delSymbol(exist);
                return TRUE;
            }
        } else {
            int err_code = 0;
            if (hashnode->type->kind == FUNCTION) {
                err_code = REDEFINED_FUNC;
            } else {
                err_code = isStruct[depth] == TRUE ? STRUCT_FIELD_ERR : REDEFINED_VAR;
            }
            errorHandler(err_code, line, hashnode->name);
            return FALSE;
        }
    }
}

// 检查当前符号是否是结构体类型定义本身（而非结构体变量）
static int checkStructType(HashNode* hashnode)
{
    if (hashnode == NULL || hashnode->type == NULL) return FALSE;
    if (hashnode->type->kind != STRUCTURE) return FALSE;
    if (hashnode->type->u.structure == NULL || NULL == hashnode->type->u.structure->name) return FALSE;
    if (strcmp(hashnode->name, hashnode->type->u.structure->name) != 0) {
        return FALSE;
    }
    return TRUE;
}
