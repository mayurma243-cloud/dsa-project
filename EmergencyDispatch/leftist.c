/*
 * leftist.c - leftist tree (leftist max-heap) ordered by request_before().
 *
 * Every node stores its null-path length (npl): the length of the shortest
 * path to a missing child. Leftist property: npl(left) >= npl(right), so the
 * right spine has at most log2(n+1) nodes. Every operation is built on
 * merge(), which only walks the two right spines: O(log n).
 */
#include <stdlib.h>
#include "pq_internal.h"

struct LNode {
    Request       data;
    int           npl;
    struct LNode *left;
    struct LNode *right;
};

static int npl(const LNode *n) { return n ? n->npl : -1; }

LNode *lt_merge(LNode *a, LNode *b)
{
    LNode *tmp;
    if (a == NULL) return b;
    if (b == NULL) return a;
    if (request_before(&b->data, &a->data)) {  /* a must be the higher root */
        tmp = a; a = b; b = tmp;
    }
    a->right = lt_merge(a->right, b);          /* recursion depth O(log n) */
    if (npl(a->left) < npl(a->right)) {        /* restore leftist property */
        tmp = a->left; a->left = a->right; a->right = tmp;
    }
    a->npl = npl(a->right) + 1;
    return a;
}

PQStatus lt_insert(LNode **root, const Request *r)
{
    LNode *n = (LNode *)malloc(sizeof *n);
    if (n == NULL) return PQ_NOMEM;
    n->data = *r;
    n->npl = 0;
    n->left = n->right = NULL;
    *root = lt_merge(*root, n);
    return PQ_OK;
}

PQStatus lt_extract(LNode **root, Request *out)
{
    LNode *old = *root;
    if (old == NULL) return PQ_EMPTY;
    if (out) *out = old->data;
    *root = lt_merge(old->left, old->right);
    free(old);
    return PQ_OK;
}

const Request *lt_top(const LNode *root)
{
    return root ? &root->data : NULL;
}

/*
 * Iterative pre-order copy. The LEFT side of a leftist tree may be O(n) deep,
 * so recursion is avoided; an explicit stack of 'count' pointers is used.
 */
int lt_copy(const LNode *root, int count, Request *out, int max)
{
    const LNode **stack;
    int top = 0, n = 0;
    if (root == NULL || max <= 0) return 0;
    stack = (const LNode **)malloc((size_t)(count + 1) * sizeof *stack);
    if (stack == NULL) return -1;
    stack[top++] = root;
    while (top > 0 && n < max) {
        const LNode *cur = stack[--top];
        out[n++] = cur->data;
        if (cur->right) stack[top++] = cur->right;
        if (cur->left)  stack[top++] = cur->left;
    }
    free(stack);
    return n;
}

/* Free every node in O(n) time and O(1) extra space using right rotations. */
void lt_free(LNode *root)
{
    while (root) {
        if (root->left) {
            LNode *l = root->left;
            root->left = l->right;
            l->right = root;
            root = l;
        } else {
            LNode *r = root->right;
            free(root);
            root = r;
        }
    }
}

/*
 * Change every key, then rebuild in O(n): turn every node into a one-node
 * tree and merge them pairwise through a circular FIFO queue.
 * Memory is reserved first, so on failure nothing is changed.
 */
PQStatus lt_update_all(LNode **root, int count, PQUpdateFn fn, void *ctx)
{
    LNode **q;
    int head = 0, tail = 1, i, items;
    if (*root == NULL || count <= 0) return PQ_OK;
    q = (LNode **)malloc((size_t)count * sizeof *q);
    if (q == NULL) return PQ_NOMEM;

    q[0] = *root;                       /* breadth-first collection */
    while (head < tail) {
        LNode *n = q[head++];
        if (n->left)  q[tail++] = n->left;
        if (n->right) q[tail++] = n->right;
    }
    for (i = 0; i < tail; i++) {        /* detach and update every node */
        fn(&q[i]->data, ctx);
        q[i]->left = q[i]->right = NULL;
        q[i]->npl = 0;
    }
    items = tail;                       /* pairwise merge, queue is full */
    head = 0;
    tail = 0;
    while (items > 1) {
        LNode *a = q[head]; head = (head + 1) % count;
        LNode *b = q[head]; head = (head + 1) % count;
        q[tail] = lt_merge(a, b);  tail = (tail + 1) % count;
        items--;
    }
    *root = q[head];
    free(q);
    return PQ_OK;
}
