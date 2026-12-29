#include "tree.h"

#define WHITE_SPACE "  "

static Node* alloc_head = NULL;

Node* CreateNode(int type, const char* data, int line, int column)
{
    Node* node = (Node*)calloc(1, sizeof(Node));
    if (node == NULL) {
        perror("calloc");
        exit(EXIT_FAILURE);
    }

    node->next_alloc = alloc_head;
    alloc_head = node;

    node->type = type;
    if (data == NULL) {
        node->data.str[0] = '\0';
    } else {
        if (type == TYPE_INT) {
            node->data.i = strtoll(data, NULL, 10);
        } else if (type == TYPE_FLOAT) {
            node->data.f = strtod(data, NULL);
        } else {
            snprintf(node->data.str, sizeof(node->data.str), "%s", data);
        }
    }

    node->line = line;
    node->column = column;
    node->level = 0;
    node->child_ptr = 0;
    node->prod_id = -1;
    return node;
}

void AddChild(Node* parent, int prod_id, Node* child)
{
    if (parent == NULL) return;
    if (parent->child_ptr < MAX_CHILD) {
        parent->children[parent->child_ptr++] = child;
    }
    parent->prod_id = prod_id;
}

void AddChildren(Node* parent, int prod_id, int childnum, ...)
{
    if (parent == NULL) return;
    parent->prod_id = prod_id;
    va_list child_list;
    va_start(child_list, childnum);
    for (int i = 0; i < childnum; i++) {
        Node* child = va_arg(child_list, Node*);
        if (parent->child_ptr < MAX_CHILD) {
            parent->children[parent->child_ptr++] = child;
        }
    }
    va_end(child_list);
}

int PrintNode(Node* node)
{
    if (node == NULL) return -1;
    int has_child = FALSE;
    for (int i = 0; i < node->level; i++) {
        printf(WHITE_SPACE);
    }
    switch (node->type) {
    case TYPE_NONTERMINAL:
        printf("%s (%d)\n", node->data.str, node->line);
        has_child = TRUE;
        break;
    case TYPE_TERMINAL:
        printf("%s\n", node->data.str);
        break;
    case TYPE_TYPE:
        printf("TYPE: %s\n", node->data.str);
        break;
    case TYPE_ID:
        printf("ID: %s\n", node->data.str);
        break;
    case TYPE_INT:
        printf("INT: %lld\n", node->data.i);
        break;
    case TYPE_FLOAT:
        printf("FLOAT: %f\n", (float)node->data.f);
        break;
    case TYPE_RELOP:
        printf("RELOP\n");
        break;
    default:
        printf("Wrong TYPE when printing a node!\n");
        break;
    }
    return has_child;
}

void PrintTree(Node* root, int level)
{
    if (root == NULL) return;
    root->level = level;
    if (PrintNode(root) == TRUE) {
        for (int i = 0; i < root->child_ptr; i++) {
            PrintTree(root->children[i], level + 1);
        }
    }
}

void FreeAllNodes(void)
{
    Node* cur = alloc_head;
    while (cur != NULL) {
        Node* next = cur->next_alloc;
        free(cur);
        cur = next;
    }
    alloc_head = NULL;
}
