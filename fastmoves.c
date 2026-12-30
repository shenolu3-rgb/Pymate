/* Move generation + scoring for sunfish. Mirrors Position.gen_moves() and
   Position.value() in sunfish_nnue_fast.py exactly. */
#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include <string.h>

enum { A1 = 91, H1 = 98, A8 = 21, H8 = 28, N = -10, E = 1, S = 10, W = -1 };
static long T[6][120];              /* P N B R Q K */
static const char PIECES[] = "PNBRQK";
static const int DIRS[6][8] = {
    {0},
    {N+N+E, E+N+E, E+S+E, S+S+E, S+S+W, W+S+W, W+N+W, N+N+W},
    {N+E, S+E, S+W, N+W},
    {N, E, S, W},
    {N, E, S, W, N+E, S+E, S+W, N+W},
    {N, E, S, W, N+E, S+E, S+W, N+W}};
static const int NDIRS[6] = {0, 8, 4, 4, 8, 8};

static int white(int c) { return c && strchr(PIECES, c) ? (int)(strchr(PIECES, c) - PIECES) : -1; }
static int black(int c) { return c >= 'a' ? white(c - 32) : -1; }

static PyObject *set_tables(PyObject *self, PyObject *pst)
{
    for (int p = 0; p < 6; p++) {
        char key[2] = {PIECES[p], 0};
        PyObject *row = PyDict_GetItemString(pst, key);
        if (!row || !PyTuple_Check(row) || PyTuple_GET_SIZE(row) != 120) {
            PyErr_SetString(PyExc_ValueError, "bad piece-square table");
            return NULL;
        }
        for (int i = 0; i < 120; i++) {
            T[p][i] = PyLong_AsLong(PyTuple_GET_ITEM(row, i));
            if (PyErr_Occurred()) return NULL;
        }
    }
    Py_RETURN_NONE;
}

typedef struct {
    const Py_UCS1 *b;
    long ep, kp, low;
    PyTypeObject *cls;
    PyObject *out;
} Gen;

/* Score move (i, j, prom) and append (score, Move) if score >= low */
static int add(Gen *g, int i, int j, char prom)
{
    int p = white(g->b[i]), q = black(g->b[j]);
    long v = T[p][j] - T[p][i];
    if (q >= 0) v += T[q][119 - j];
    if (labs(j - g->kp) < 2) v += T[5][119 - j];
    if (p == 5 && abs(i - j) == 2)
        v += T[3][(i + j) / 2] - T[3][j < i ? A1 : H1];
    if (p == 0) {
        if (j >= A8 && j <= H8) v += T[white(prom)][j] - T[0][j];
        if (j == g->ep) v += T[0][119 - (j + S)];
    }
    if (v < g->low) return 0;

    PyObject *move = g->cls->tp_alloc(g->cls, 3);
    if (!move) return -1;
    char text[1] = {prom};
    PyObject *a = PyLong_FromLong(i), *b = PyLong_FromLong(j);
    PyObject *c = PyUnicode_FromStringAndSize(text, prom ? 1 : 0);
    if (!a || !b || !c) {
        Py_XDECREF(a); Py_XDECREF(b); Py_XDECREF(c); Py_DECREF(move);
        return -1;
    }
    PyTuple_SET_ITEM(move, 0, a);
    PyTuple_SET_ITEM(move, 1, b);
    PyTuple_SET_ITEM(move, 2, c);
    PyObject *item = Py_BuildValue("(lN)", v, move);
    if (!item) return -1;
    int err = PyList_Append(g->out, item);
    Py_DECREF(item);
    return err;
}

#define ADD(i, j, prom) do { if (add(&g, i, j, prom)) goto fail; } while (0)

/* scored_moves(board, wc_west, wc_east, ep, kp, low, Move)
   -> [(value, move), ...] with value >= low, best first */
static PyObject *scored_moves(PyObject *self, PyObject *args)
{
    PyObject *board;
    int wc0, wc1;
    Gen g;
    if (!PyArg_ParseTuple(args, "UpplllO!", &board, &wc0, &wc1, &g.ep, &g.kp,
                          &g.low, &PyType_Type, &g.cls))
        return NULL;
    if (PyUnicode_GET_LENGTH(board) != 120 || PyUnicode_KIND(board) != PyUnicode_1BYTE_KIND
            || !PyType_IsSubtype(g.cls, &PyTuple_Type)) {
        PyErr_SetString(PyExc_ValueError, "bad board or move type");
        return NULL;
    }
    const Py_UCS1 *b = g.b = PyUnicode_1BYTE_DATA(board);
    if (!(g.out = PyList_New(0))) return NULL;

    for (int i = A8; i <= H1; i++) {
        int p = white(b[i]);
        if (p < 0) continue;
        if (p == 0) {
            static const int pawn[4] = {N, N+N, N+W, N+E};
            for (int k = 0; k < 4; k++) {
                int d = pawn[k], j = i + d, q = b[j];
                if (d == N || d == N+N) {
                    if (q != '.') continue;
                    if (d == N+N && (i < A1 + N || b[i + N] != '.')) continue;
                } else if (q == ' ' || q == '\n' || white(q) >= 0) {
                    continue;
                } else if (q == '.' && j != g.ep && labs(j - g.kp) >= 2) {
                    continue;
                }
                if (j <= H8) {
                    for (const char *pr = "NBRQ"; *pr; pr++) ADD(i, j, *pr);
                } else {
                    ADD(i, j, 0);
                }
            }
            continue;
        }
        for (int k = 0; k < NDIRS[p]; k++) {
            int d = DIRS[p][k];
            for (int j = i + d; j >= 0 && j < 120; j += d) {
                int q = b[j];
                if (q == ' ' || q == '\n' || white(q) >= 0) break;
                ADD(i, j, 0);
                if (p == 1 || p == 5 || q != '.') break;
                if (i == A1 && b[j + E] == 'K' && wc0) ADD(j + E, j + W, 0);
                if (i == H1 && b[j + W] == 'K' && wc1) ADD(j + W, j + E, 0);
            }
        }
    }
    if (PyList_Sort(g.out) || PyList_Reverse(g.out)) goto fail;
    return g.out;
fail:
    Py_DECREF(g.out);
    return NULL;
}

static PyMethodDef methods[] = {
    {"set_tables", set_tables, METH_O, NULL},
    {"scored_moves", scored_moves, METH_VARARGS, NULL},
    {NULL, NULL, 0, NULL}};
static struct PyModuleDef module = {
    PyModuleDef_HEAD_INIT, "fastmoves", NULL, -1, methods};
PyMODINIT_FUNC PyInit_fastmoves(void) { return PyModule_Create(&module); }
