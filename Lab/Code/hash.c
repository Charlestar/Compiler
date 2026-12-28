#include "hash.h"

typedef unsigned int uint;

HashNode* HashTable[HASH_SIZE];
HashNode* DepthStack[MAX_DEPTH];
int depth = 0;

// 用于在分析时提供靶子，避免额外开辟空间来表示基本类型
Type Type_int = {.kind = BASIC, .u.basic = INT, .next_alloc = NULL};
Type Type_float = {.kind = BASIC, .u.basic = FLOAT, .next_alloc = NULL};

static Type* type_pool_head = NULL;
static FieldList* field_pool_head = NULL;

static uint pjw_hashfunc(const char* name)
{
    uint val = 0, i;
    if (name == NULL) return 0;
    for (; *name; ++name) {
        val = (val << 2) + (unsigned char)(*name);
        if ((i = val & ~HASH_MASK) != 0) {
            val = (val ^ (i >> 12)) & HASH_MASK;
        }
    }
    return val & HASH_MASK;
}

Type* allocType(int kind)
{
    Type* type = (Type*)calloc(1, sizeof(Type));
    if (type == NULL) {
        perror("calloc");
        exit(EXIT_FAILURE);
    }
    type->kind = kind;
    type->next_alloc = type_pool_head;
    type_pool_head = type;
    return type;
}

HashNode* initSymbol(const char* name, Type* type, int d)
{
    HashNode* hashnode = (HashNode*)calloc(1, sizeof(HashNode));
    if (hashnode == NULL) {
        perror("calloc");
        exit(EXIT_FAILURE);
    }
    hashnode->name = name;
    hashnode->type = type;
    hashnode->depth = d;
    hashnode->id = -1;
    hashnode->is_param = FALSE;
    hashnode->next_hash = NULL;
    hashnode->next_field_symbol = NULL;
    return hashnode;
}

FieldList* initFieldList(const char* name, Type* type)
{
    FieldList* field = (FieldList*)calloc(1, sizeof(FieldList));
    if (field == NULL) {
        perror("calloc");
        exit(EXIT_FAILURE);
    }
    field->name = name;
    field->type = type;
    field->next = NULL;
    field->next_alloc = field_pool_head;
    field_pool_head = field;
    return field;
}

void initHashTable(void)
{
    static const char read_name[] = "read";
    static const char write_name[] = "write";

    if (findSymbol(read_name) == NULL) {
        Type* read_type = allocType(FUNCTION);
        read_type->u.function.return_type = &Type_int;
        read_type->u.function.params = NULL;
        read_type->u.function.status = DEF;
        insertSymbol(initSymbol(read_name, read_type, 0));
    }

    if (findSymbol(write_name) == NULL) {
        Type* write_type = allocType(FUNCTION);
        write_type->u.function.return_type = &Type_int;
        write_type->u.function.params = initFieldList(write_name, &Type_int);
        write_type->u.function.status = DEF;
        insertSymbol(initSymbol(write_name, write_type, 0));
    }
}

void resetSymbolTable(void)
{
    for (int d = MAX_DEPTH - 1; d >= 0; d--) {
        if (DepthStack[d] != NULL) {
            delField(d);
        }
    }
    memset(HashTable, 0, sizeof(HashTable));
    memset(DepthStack, 0, sizeof(DepthStack));
    depth = 0;

    Type* t = type_pool_head;
    while (t != NULL) {
        Type* next = t->next_alloc;
        free(t);
        t = next;
    }
    type_pool_head = NULL;

    FieldList* f = field_pool_head;
    while (f != NULL) {
        FieldList* next = f->next_alloc;
        free(f);
        f = next;
    }
    field_pool_head = NULL;
}

// 是按深度插入哈希表的，总保证哈希表前面的是高深度
void insertSymbol(HashNode* hashnode)
{
    if (hashnode == NULL || hashnode->name == NULL) return;
    if (hashnode->depth < 0 || hashnode->depth >= MAX_DEPTH) return;

    uint key = pjw_hashfunc(hashnode->name);

    if (NULL == HashTable[key] || HashTable[key]->depth <= hashnode->depth) {
        hashnode->next_hash = HashTable[key];
        HashTable[key] = hashnode;
    } else {
        HashNode* insert = HashTable[key];
        while (insert->next_hash != NULL) {
            if (insert->next_hash->depth <= hashnode->depth) break;
            insert = insert->next_hash;
        }
        hashnode->next_hash = insert->next_hash;
        insert->next_hash = hashnode;
    }

    hashnode->next_field_symbol = DepthStack[hashnode->depth];
    DepthStack[hashnode->depth] = hashnode;
}

// 根据名称从哈希表中寻找符号，不论depth，返回找到的第一个
HashNode* findSymbol(const char* name)
{
    if (name == NULL) return NULL;
    uint key = pjw_hashfunc(name);
    HashNode* search = HashTable[key];
    while (search != NULL) {
        if (strcmp(name, search->name) == 0) {
            return search;
        }
        search = search->next_hash;
    }
    return NULL;
}

// 删除某一深度的所有符号，正确地从哈希桶中摘除对应节点
void delField(int d)
{
    if (d < 0 || d >= MAX_DEPTH) return;
    HashNode* del = DepthStack[d];
    while (del != NULL) {
        HashNode* deleted = del;
        del = deleted->next_field_symbol;

        uint key = pjw_hashfunc(deleted->name);
        HashNode** cur = &HashTable[key];
        while (*cur != NULL && *cur != deleted) {
            cur = &(*cur)->next_hash;
        }
        if (*cur == deleted) {
            *cur = deleted->next_hash;
        }
        free(deleted);
    }
    DepthStack[d] = NULL;
}

void delSymbol(HashNode* del)
{
    if (del == NULL || del->depth < 0 || del->depth >= MAX_DEPTH) return;

    uint key = pjw_hashfunc(del->name);
    HashNode** hcur = &HashTable[key];
    while (*hcur != NULL && *hcur != del) {
        hcur = &(*hcur)->next_hash;
    }
    if (*hcur == del) {
        *hcur = del->next_hash;
    }

    HashNode** scur = &DepthStack[del->depth];
    while (*scur != NULL && *scur != del) {
        scur = &(*scur)->next_field_symbol;
    }
    if (*scur == del) {
        *scur = del->next_field_symbol;
    }

    free(del);
}

void push(void)
{
    if (depth + 1 >= MAX_DEPTH) {
        fprintf(stderr, "Scope nesting depth exceeded maximum (%d).\n", MAX_DEPTH);
        exit(EXIT_FAILURE);
    }
    depth += 1;
}

void pop(void)
{
    delField(depth);
    if (depth > 0) {
        depth -= 1;
    }
}

// 根据DepthStack中的内容，将HashNode链转化成FieldList链
// 注意这里涉及到链表转置，因为插入DepthStack[d]时是倒着插的
FieldList* conv2FieldList(int d)
{
    if (d < 0 || d >= MAX_DEPTH) return NULL;
    HashNode* hash = DepthStack[d];
    if (hash == NULL) return NULL;
    FieldList* field = initFieldList(hash->name, hash->type);
    FieldList* start = field;

    hash = hash->next_field_symbol;
    while (hash != NULL) {
        start = initFieldList(hash->name, hash->type);
        start->next = field;
        field = start;
        hash = hash->next_field_symbol;
    }
    return start;
}
