#ifndef HASH_H
#define HASH_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HASH_MASK 0x3fff
#define HASH_SIZE (HASH_MASK + 1)
#define MAX_DEPTH 1000
#define TRUE 1
#define FALSE 0

enum { INT, FLOAT };
// DEF定义只能有一次，DEC声明可以多次
enum { DEC, DEF };

typedef struct Type_ {
    enum { BASIC, ARRAY, STRUCTURE, FUNCTION } kind;
    union {
        // 基本类型
        int basic;
        // 数组类型信息包括元素类型与数组大小构成
        struct {
            struct Type_* elem;
            int size;
            int dim;
            // 一个维度占据的空间
            int space;
        } array;
        // 结构体类型信息是一个链表
        struct FieldList_* structure;
        // 函数类型
        struct {
            struct Type_* return_type;
            struct FieldList_* params;
            int status;
        } function;
    } u;
    struct Type_* next_alloc;
} Type;

typedef struct FieldList_ {
    const char* name;         // 域的名字
    struct Type_* type;       // 域的类型
    struct FieldList_* next;  // 下一个域
    struct FieldList_* next_alloc;
} FieldList;

typedef struct HashNode_ {
    const char* name;
    struct Type_* type;
    int depth;
    int id;        // 用于在中间代码中给变量重命名
    int is_param;  // 标记是否是函数参数
    struct HashNode_* next_hash;
    struct HashNode_* next_field_symbol;
} HashNode;

extern HashNode* HashTable[HASH_SIZE];
// 域中元素是倒着插入到DepthStack的链表的。
extern HashNode* DepthStack[MAX_DEPTH];
extern int depth;
extern Type Type_int;
extern Type Type_float;

extern Type* allocType(int kind);
extern HashNode* initSymbol(const char* name, Type* type, int d);
extern FieldList* initFieldList(const char* name, Type* type);
extern void insertSymbol(HashNode* hashnode);
extern HashNode* findSymbol(const char* name);
extern void delField(int d);
extern void delSymbol(HashNode* del);
extern void push(void);
extern void pop(void);
extern FieldList* conv2FieldList(int d);
extern void initHashTable(void);
extern void resetSymbolTable(void);

#endif
