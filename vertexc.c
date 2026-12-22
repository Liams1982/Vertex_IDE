/* ============================================================
   vertexc.c - Vertex Compiler with file/line tracking
   ============================================================ */

#define _POSIX_C_SOURCE 200809L

/* ================== Includes ================== */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdint.h>

/* ================== Token Types ================== */

typedef enum {
    TOK_EOF = 0,
    TOK_ENTER, TOK_EXIT, TOK_RUN, TOK_STOP,
    TOK_IMPORT, TOK_CONST, TOK_TYPE, TOK_VAR,
    TOK_FUNC, TOK_PROC,
    TOK_CLASS, TOK_RECORD, TOK_EXTENDS,
    TOK_PRIVATE, TOK_PUBLIC,
    TOK_VIRTUAL, TOK_OVERRIDE,
    TOK_IF, TOK_THEN, TOK_ELSE,
    TOK_FOR, TOK_TO, TOK_DOWNTO, TOK_DO,
    TOK_WHILE, TOK_REPEAT, TOK_UNTIL,
    TOK_WITH,
    TOK_ATTEMPT, TOK_RECOVER,
    TOK_BREAK, TOK_CONTINUE,
    TOK_NEW, TOK_DISPOSE,
    TOK_ASM,
    TOK_ABSOLUTE,
    TOK_PRINT,
    TOK_INPUT,
    TOK_SIZEOF, TOK_OFFSETOF,
    TOK_ARRAY, TOK_OF, TOK_END,
    TOK_CONSTRUCTOR, TOK_DESTRUCTOR,

    /* Operators */
    TOK_ASSIGN,
    TOK_PLUS, TOK_MINUS, TOK_STAR, TOK_SLASH,
    TOK_DIV, TOK_MOD, TOK_SHL, TOK_SHR,
    TOK_AND, TOK_OR, TOK_XOR, TOK_NOT,
    TOK_EQ, TOK_NEQ, TOK_LT, TOK_GT, TOK_LE, TOK_GE,
    TOK_AT, TOK_CARET,
    TOK_LPAREN, TOK_RPAREN,
    TOK_LBRACKET, TOK_RBRACKET,
    TOK_DOT, TOK_DOTDOT,
    TOK_COLON, TOK_SEMICOLON, TOK_EQUALS, TOK_COMMA,

    TOK_TRUE, TOK_FALSE,
    TOK_IDENT, TOK_NUMBER, TOK_REAL, TOK_STRING, TOK_CHAR
} TokenType;

/* ================== AST Node Types ================== */

typedef enum {
    NODE_PROGRAM,
    NODE_IMPORT,
    NODE_CONST_DECL,
    NODE_TYPE_DECL,
    NODE_VAR_DECL,
    NODE_FUNC_DECL,
    NODE_PROC_DECL,
    NODE_CLASS_DECL,
    NODE_RECORD_DECL,
    NODE_ARRAY_TYPE,
    NODE_POINTER_TYPE,
    NODE_SIMPLE_TYPE,
    NODE_PROC_TYPE,
    NODE_FUNC_TYPE,
    NODE_MAIN_BODY,
    NODE_BLOCK,
    NODE_ASSIGN,
    NODE_PRINT,
    NODE_INPUT,
    NODE_IF,
    NODE_FOR,
    NODE_WHILE,
    NODE_REPEAT,
    NODE_WITH,
    NODE_ATTEMPT,
    NODE_BREAK,
    NODE_CONTINUE,
    NODE_RETURN,
    NODE_NEW,
    NODE_DISPOSE,
    NODE_ASM,
    NODE_BINOP,
    NODE_UNOP,
    NODE_NUMBER,
    NODE_REAL,
    NODE_STRING,
    NODE_VAR,
    NODE_ARRAY_INDEX,
    NODE_RECORD_FIELD,
    NODE_POINTER_DEREF,
    NODE_ADDRESS_OF,
    NODE_CALL,
    NODE_SIZEOF,
    NODE_OFFSETOF,
    NODE_ABSOLUTE,
    NODE_EMPTY,
    NODE_EXPR_STMT,
    NODE_IDENT,
    NODE_PROPERTY,
    NODE_INHERITED,
    NODE_UNIT_BEGIN,
    NODE_UNIT_END
} NodeType;

/* ================== Lexer/Token Structures ================== */

typedef struct {
    const char *src;
    int pos;
    int line;           /* combined source line number */
    int orig_line;      /* original source line number (tracked via #line) */
    char *filename;     /* owned copy of current source file name */
    int filename_owned; /* 1 if filename must be freed */
} Lexer;

typedef struct {
    TokenType type;
    char *value;
    int line;           /* original source line number */
    char *filename;     /* original source file name */
    int col;            /* 1-based column of the first character */
    int col_end;        /* 1-based column just after the last character */
} Token;

typedef struct {
    Lexer *lex;
    Token *current;
    int prev_line;
    int prev_col_end;
    char *prev_file;
} Parser;

/* ================== AST Node ================== */

typedef struct ASTNode {
    NodeType type;
    struct ASTNode *next;
    int line;
    char *filename;
    union {
        struct { char *path; } import;
        struct { char *name; struct ASTNode *type_expr; struct ASTNode *value; int flags; int vis; } decl;
        struct { char *name; struct ASTNode *params; struct ASTNode *return_type; struct ASTNode *body; int is_method; char *class_name; int is_virtual; int is_override; int is_abstract; int vis; } func;
        struct { char *name; struct ASTNode *extends; struct ASTNode *fields; struct ASTNode *methods; char *base; } class;
        struct { char *name; struct ASTNode *type_expr; char *read; char *write; int vis; } property;
        struct { char *name; struct ASTNode *fields; } record;
        struct { struct ASTNode *low; struct ASTNode *high; struct ASTNode *base; } array_type;
        struct { struct ASTNode *base; } pointer_type;
        struct { char *name; } simple_type;
        struct { struct ASTNode *params; struct ASTNode *return_type; } proc_type;
        struct { struct ASTNode *stmt_list; } block;
        struct { struct ASTNode *lvalue; struct ASTNode *expr; } assign;
        struct { struct ASTNode *expr; } print;
        struct { struct ASTNode *var; } input_var;
        struct { struct ASTNode *cond; struct ASTNode *then_stmt; struct ASTNode *else_stmt; } if_stmt;
        struct { char *var; struct ASTNode *start; struct ASTNode *end; int downto; struct ASTNode *body; } for_stmt;
        struct { struct ASTNode *cond; struct ASTNode *body; } while_stmt;
        struct { struct ASTNode *body; struct ASTNode *cond; } repeat_stmt;
        struct { struct ASTNode *expr; struct ASTNode *body; } with_stmt;
        struct { struct ASTNode *body; char *err_var; struct ASTNode *recover; } attempt;
        struct { struct ASTNode *var; char *class_name; struct ASTNode *args; } new_stmt;
        struct { struct ASTNode *ptr; } dispose;
        struct { char *code; } asm;
        struct { struct ASTNode *left; struct ASTNode *right; int op; } binop;
        struct { struct ASTNode *operand; int op; } unop;
        struct { char *value; } number;
        struct { char *value; } string;
        struct { char *name; } var;
        struct { struct ASTNode *array_expr; struct ASTNode *index_expr; } array_index;
        struct { struct ASTNode *record_expr; char *field; } record_field;
        struct { struct ASTNode *ptr_expr; } pointer_deref;
        struct { struct ASTNode *expr; } address_of;
        struct { struct ASTNode *func; struct ASTNode *args; } call;
        struct { struct ASTNode *type_expr; char *type_name; char *field_name; } size_offset;
        struct { struct ASTNode *addr_expr; } absolute;
        struct { struct ASTNode *expr; } return_stmt;
        struct { struct ASTNode *expr; } expr_stmt;
    } data;
} ASTNode;

/* ================== Global State ================== */

static int error_count = 0;

/* ================== Helpers ================== */

static ASTNode *new_node(NodeType type, int line, const char *filename) {
    ASTNode *n = calloc(1, sizeof(ASTNode));
    n->type = type;
    n->line = line;
    n->filename = filename ? strdup(filename) : NULL;
    return n;
}

static char *my_strndup(const char *s, size_t n) {
    size_t len = strnlen(s, n);
    char *d = malloc(len + 1);
    if (!d) return NULL;
    memcpy(d, s, len);
    d[len] = '\0';
    return d;
}


/* Escape \ and " for use inside #line "..." directives */
static char *escape_for_line_directive(const char *path) {
    if (!path) path = "";
    size_t n = 0;
    for (const char *s = path; *s; s++)
        n += (*s == '\\' || *s == '"') ? 2 : 1;
    char *out = malloc(n + 1);
    if (!out) return NULL;
    char *d = out;
    for (const char *s = path; *s; s++) {
        if (*s == '\\' || *s == '"') *d++ = '\\';
        *d++ = *s;
    }
    *d = '\0';
    return out;
}

/* ================== Lexer ================== */

static void skip_whitespace_and_comments(Lexer *lex) {
    while (lex->src[lex->pos]) {
        char c = lex->src[lex->pos];
        if (isspace((unsigned char)c)) {
            if (c == '\n') {
                lex->line++;
                lex->orig_line++;
            }
            lex->pos++;
        } else if (c == '{') {
            lex->pos++;
            while (lex->src[lex->pos] && lex->src[lex->pos] != '}') {
                if (lex->src[lex->pos] == '\n') {
                    lex->line++;
                    lex->orig_line++;
                }
                lex->pos++;
            }
            if (lex->src[lex->pos] == '}') lex->pos++;
        } else if (c == '/' && lex->src[lex->pos+1] == '/') {
            lex->pos += 2;
            while (lex->src[lex->pos] && lex->src[lex->pos] != '\n') lex->pos++;
        } else {
            break;
        }
    }
}

static char *read_ident(Lexer *lex) {
    int start = lex->pos;
    while (isalnum((unsigned char)lex->src[lex->pos]) || lex->src[lex->pos] == '_')
        lex->pos++;
    return my_strndup(lex->src + start, (size_t)(lex->pos - start));
}

static char *read_number(Lexer *lex) {
    int start = lex->pos;
    while (isdigit((unsigned char)lex->src[lex->pos])) lex->pos++;
    if (lex->src[lex->pos] == '.' && isdigit((unsigned char)lex->src[lex->pos+1])) {
        lex->pos++;
        while (isdigit((unsigned char)lex->src[lex->pos])) lex->pos++;
        return my_strndup(lex->src + start, (size_t)(lex->pos - start));
    }
    return my_strndup(lex->src + start, (size_t)(lex->pos - start));
}

static char *read_string_with_escapes(Lexer *lex) {
    lex->pos++;
    char *result = NULL;
    size_t len = 0;
    while (lex->src[lex->pos] && lex->src[lex->pos] != '"') {
        char c = lex->src[lex->pos];
        if (c == '\\') {
            lex->pos++;
            if (lex->src[lex->pos] == '"') {
                result = realloc(result, len + 2);
                result[len++] = '"';
                result[len] = '\0';
                lex->pos++;
            } else if (lex->src[lex->pos] == '\\') {
                result = realloc(result, len + 2);
                result[len++] = '\\';
                result[len] = '\0';
                lex->pos++;
            } else if (lex->src[lex->pos] == 'n') {
                result = realloc(result, len + 2);
                result[len++] = '\n';
                result[len] = '\0';
                lex->pos++;
            } else if (lex->src[lex->pos] == 't') {
                result = realloc(result, len + 2);
                result[len++] = '\t';
                result[len] = '\0';
                lex->pos++;
            } else {
                result = realloc(result, len + 3);
                result[len++] = '\\';
                result[len++] = lex->src[lex->pos];
                result[len] = '\0';
                lex->pos++;
            }
        } else {
            result = realloc(result, len + 2);
            result[len++] = c;
            result[len] = '\0';
            lex->pos++;
        }
    }
    if (lex->src[lex->pos] == '"') lex->pos++;
    if (!result) {
        result = malloc(1);
        result[0] = '\0';
    }
    return result;
}

static Token *make_token(TokenType type, char *value, int line, const char *filename) {
    Token *t = malloc(sizeof(Token));
    t->type = type;
    t->value = value;
    t->line = line;
    t->filename = filename ? strdup(filename) : NULL;
    return t;
}

/* Handle #line directive: update lexer's file and line */
static void handle_line_directive(Lexer *lex) {
    /* format: #line <number> "filename" */
    lex->pos++; /* skip '#' */
    while (isspace((unsigned char)lex->src[lex->pos])) lex->pos++;
    if (strncmp(lex->src + lex->pos, "line", 4) != 0) {
        /* Not a line directive — leave '#' for the unexpected-char path */
        lex->pos--;
        return;
    }
    lex->pos += 4;
    while (isspace((unsigned char)lex->src[lex->pos])) lex->pos++;
    int num = 0;
    while (isdigit((unsigned char)lex->src[lex->pos])) {
        num = num * 10 + (lex->src[lex->pos] - '0');
        lex->pos++;
    }
    while (isspace((unsigned char)lex->src[lex->pos])) lex->pos++;
    if (lex->src[lex->pos] == '"') {
        lex->pos++;
        int start = lex->pos;
        while (lex->src[lex->pos] && lex->src[lex->pos] != '"') lex->pos++;
        int len = lex->pos - start;
        /* Unescape \ and \" inside the directive string */
        {
            char *raw = my_strndup(lex->src + start, len);
            size_t cap = (size_t)len + 1;
            char *fname = malloc(cap);
            size_t di = 0;
            for (size_t si = 0; raw && raw[si]; si++) {
                if (raw[si] == '\\' && raw[si + 1]) {
                    si++;
                    fname[di++] = raw[si];
                } else {
                    fname[di++] = raw[si];
                }
            }
            if (fname) fname[di] = '\0';
            free(raw);
            if (lex->src[lex->pos] == '"') lex->pos++;
        if (lex->filename_owned && lex->filename)
            free(lex->filename);
        lex->filename = fname;
        lex->filename_owned = 1;
        /* #line N → next source line is N (do not pre-decrement) */
        lex->orig_line = num;
    }
    while (lex->src[lex->pos] && lex->src[lex->pos] != '\n') lex->pos++;
    if (lex->src[lex->pos] == '\n') {
        lex->pos++;
        lex->line++;
        /* do NOT do lex->orig_line++ here */
    }
}
}

static int g_tok_start_pos = 0;
static Token *get_token_raw(Lexer *lex) {
    /* handle BOM */
    if (lex->pos == 0) {
        const unsigned char *s = (const unsigned char *)lex->src;
        if (s[0] == 0xEF && s[1] == 0xBB && s[2] == 0xBF) lex->pos += 3;
        else if (s[0] == 0xFF && s[1] == 0xFE) {
            fprintf(stderr, "Error: Source file is UTF-16 LE.\n");
            exit(1);
        }
        else if (s[0] == 0xFE && s[1] == 0xFF) {
            fprintf(stderr, "Error: Source file is UTF-16 BE.\n");
            exit(1);
        }
        else if ((s[0] == 0xFF && s[1] == 0xFE && s[2] == 0x00 && s[3] == 0x00) ||
                 (s[0] == 0x00 && s[1] == 0x00 && s[2] == 0xFE && s[3] == 0xFF)) {
            fprintf(stderr, "Error: Source file is UTF-32.\n");
            exit(1);
        }
    }

    skip_whitespace_and_comments(lex);
    g_tok_start_pos = lex->pos;
    if (!lex->src[lex->pos]) return make_token(TOK_EOF, NULL, lex->orig_line, lex->filename);

    char c = lex->src[lex->pos];
    int orig_line = lex->orig_line;
    const char *filename = lex->filename;

    /* Check for line directive */
    if (c == '#' && strncmp(lex->src + lex->pos, "#line", 5) == 0) {
        handle_line_directive(lex);
        return get_token_raw(lex);
    }

    switch (c) {
        case '+': lex->pos++; return make_token(TOK_PLUS, NULL, orig_line, filename);
        case '-': lex->pos++; return make_token(TOK_MINUS, NULL, orig_line, filename);
        case '*': lex->pos++; return make_token(TOK_STAR, NULL, orig_line, filename);
        case '/': lex->pos++; return make_token(TOK_SLASH, NULL, orig_line, filename);
        case '(': lex->pos++; return make_token(TOK_LPAREN, NULL, orig_line, filename);
        case ')': lex->pos++; return make_token(TOK_RPAREN, NULL, orig_line, filename);
        case '[': lex->pos++; return make_token(TOK_LBRACKET, NULL, orig_line, filename);
        case ']': lex->pos++; return make_token(TOK_RBRACKET, NULL, orig_line, filename);
        case ':': lex->pos++; return make_token(TOK_COLON, NULL, orig_line, filename);
        case ';': lex->pos++; return make_token(TOK_SEMICOLON, NULL, orig_line, filename);
        case ',': lex->pos++; return make_token(TOK_COMMA, NULL, orig_line, filename);
        case '=': lex->pos++; return make_token(TOK_EQUALS, NULL, orig_line, filename);
        case '@': lex->pos++; return make_token(TOK_AT, NULL, orig_line, filename);
        case '^': lex->pos++; return make_token(TOK_CARET, NULL, orig_line, filename);
        case '"': {
            char *s = read_string_with_escapes(lex);
            return make_token(TOK_STRING, s, orig_line, filename);
        }
        case '<':
            if (lex->src[lex->pos+1] == '-') { lex->pos += 2; return make_token(TOK_ASSIGN, NULL, orig_line, filename); }
            else if (lex->src[lex->pos+1] == '>') { lex->pos += 2; return make_token(TOK_NEQ, NULL, orig_line, filename); }
            else if (lex->src[lex->pos+1] == '=') { lex->pos += 2; return make_token(TOK_LE, NULL, orig_line, filename); }
            else { lex->pos++; return make_token(TOK_LT, NULL, orig_line, filename); }
        case '>':
            if (lex->src[lex->pos+1] == '=') { lex->pos += 2; return make_token(TOK_GE, NULL, orig_line, filename); }
            else { lex->pos++; return make_token(TOK_GT, NULL, orig_line, filename); }
        case '.':
            if (lex->src[lex->pos+1] == '.') { lex->pos += 2; return make_token(TOK_DOTDOT, NULL, orig_line, filename); }
            else { lex->pos++; return make_token(TOK_DOT, NULL, orig_line, filename); }
        default:
            if (isalpha((unsigned char)c) || c == '_') {
                char *ident = read_ident(lex);
#define KW(w,t) if (strcmp(ident, w)==0) { free(ident); return make_token(t, NULL, orig_line, filename); }
                KW("Enter", TOK_ENTER) KW("Exit", TOK_EXIT) KW("Run", TOK_RUN) KW("Stop", TOK_STOP)
                KW("Import", TOK_IMPORT) KW("Const", TOK_CONST) KW("Type", TOK_TYPE) KW("Var", TOK_VAR)
                KW("Func", TOK_FUNC) KW("Proc", TOK_PROC) KW("Class", TOK_CLASS) KW("Record", TOK_RECORD)
                KW("Extends", TOK_EXTENDS) KW("Private", TOK_PRIVATE) KW("Public", TOK_PUBLIC)
                KW("Virtual", TOK_VIRTUAL) KW("Override", TOK_OVERRIDE)
                KW("If", TOK_IF) KW("Then", TOK_THEN) KW("Else", TOK_ELSE)
                KW("For", TOK_FOR) KW("To", TOK_TO) KW("Downto", TOK_DOWNTO) KW("Do", TOK_DO)
                KW("While", TOK_WHILE) KW("Repeat", TOK_REPEAT) KW("Until", TOK_UNTIL)
                KW("With", TOK_WITH) KW("Attempt", TOK_ATTEMPT) KW("Recover", TOK_RECOVER)
                KW("Break", TOK_BREAK) KW("Continue", TOK_CONTINUE)
                KW("New", TOK_NEW) KW("Dispose", TOK_DISPOSE)
                KW("Asm", TOK_ASM) KW("Absolute", TOK_ABSOLUTE)
                KW("Print", TOK_PRINT)
                KW("Input", TOK_INPUT)
                KW("SizeOf", TOK_SIZEOF) KW("OffsetOf", TOK_OFFSETOF)
                KW("Array", TOK_ARRAY) KW("Of", TOK_OF) KW("End", TOK_END)
                KW("And", TOK_AND) KW("Or", TOK_OR) KW("Xor", TOK_XOR) KW("Not", TOK_NOT)
                KW("Div", TOK_DIV) KW("Mod", TOK_MOD) KW("Shl", TOK_SHL) KW("Shr", TOK_SHR)
                KW("Constructor", TOK_CONSTRUCTOR) KW("Destructor", TOK_DESTRUCTOR)
                KW("True", TOK_TRUE) KW("False", TOK_FALSE)
#undef KW
                return make_token(TOK_IDENT, ident, orig_line, filename);
            } else if (isdigit((unsigned char)c)) {
                char *num = read_number(lex);
                Token *t = make_token(strchr(num, '.') ? TOK_REAL : TOK_NUMBER, num, orig_line, filename);
                return t;
            } else {
                fprintf(stderr, "Unexpected character '%c' (0x%02X) at line %d in %s\n",
                        (c >= 32 && c < 127) ? c : '?', (unsigned char)c, orig_line, filename ? filename : "<unknown>");
                exit(1);
            }
    }
}

static Token *get_token(Lexer *lex) {
    Token *t = get_token_raw(lex);
    int start = g_tok_start_pos, end = lex->pos, ls = start;
    while (ls > 0 && lex->src[ls - 1] != '\n') ls--;
    t->col = start - ls + 1;
    t->col_end = end - ls + 1;
    return t;
}

static void free_token(Token *tok) {
    if (!tok) return;
    free(tok->value);
    tok->value = NULL;
    free(tok->filename);
    tok->filename = NULL;
    free(tok);
}

/* ================== Diagnostics ================== */

static const char *token_name(TokenType t) {
    switch (t) {
        case TOK_EOF: return "end of file";
        case TOK_ENTER: return "Enter"; case TOK_EXIT: return "Exit";
        case TOK_RUN: return "Run"; case TOK_STOP: return "Stop";
        case TOK_IMPORT: return "Import"; case TOK_CONST: return "Const";
        case TOK_TYPE: return "Type"; case TOK_VAR: return "Var";
        case TOK_FUNC: return "Func"; case TOK_PROC: return "Proc";
        case TOK_CLASS: return "Class"; case TOK_RECORD: return "Record";
        case TOK_EXTENDS: return "Extends";
        case TOK_PRIVATE: return "Private"; case TOK_PUBLIC: return "Public";
        case TOK_IF: return "If"; case TOK_THEN: return "Then"; case TOK_ELSE: return "Else";
        case TOK_FOR: return "For"; case TOK_TO: return "To"; case TOK_DOWNTO: return "Downto";
        case TOK_DO: return "Do"; case TOK_WHILE: return "While";
        case TOK_REPEAT: return "Repeat"; case TOK_UNTIL: return "Until";
        case TOK_WITH: return "With"; case TOK_ATTEMPT: return "Attempt";
        case TOK_RECOVER: return "Recover";
        case TOK_BREAK: return "Break"; case TOK_CONTINUE: return "Continue";
        case TOK_NEW: return "New"; case TOK_DISPOSE: return "Dispose";
        case TOK_PRINT: return "Print"; case TOK_INPUT: return "Input";
        case TOK_SIZEOF: return "SizeOf"; case TOK_ARRAY: return "Array";
        case TOK_OF: return "Of"; case TOK_END: return "End";
        case TOK_AND: return "And"; case TOK_OR: return "Or"; case TOK_NOT: return "Not";
        case TOK_TRUE: return "True"; case TOK_FALSE: return "False";
        case TOK_ASSIGN: return "'<-'"; case TOK_EQUALS: return "'='";
        case TOK_EQ: return "'='"; case TOK_NEQ: return "'<>'";
        case TOK_LT: return "'<'"; case TOK_GT: return "'>'";
        case TOK_LE: return "'<='"; case TOK_GE: return "'>='";
        case TOK_PLUS: return "'+'"; case TOK_MINUS: return "'-'";
        case TOK_STAR: return "'*'"; case TOK_SLASH: return "'/'";
        case TOK_LPAREN: return "'('"; case TOK_RPAREN: return "')'";
        case TOK_LBRACKET: return "'['"; case TOK_RBRACKET: return "']'";
        case TOK_DOT: return "'.'"; case TOK_DOTDOT: return "'..'";
        case TOK_COLON: return "':'"; case TOK_SEMICOLON: return "';'";
        case TOK_COMMA: return "','"; case TOK_AT: return "'@'";
        case TOK_CARET: return "'^'";
        case TOK_IDENT: return "identifier";
        case TOK_NUMBER: return "number"; case TOK_REAL: return "real number";
        case TOK_STRING: return "string"; case TOK_CHAR: return "character";
        case TOK_CONSTRUCTOR: return "Constructor";
        case TOK_DESTRUCTOR: return "Destructor";
        default: return "token";
    }
}

/* ================== Error Handling ================== */

static int ci_equal(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == *b;
}

static const char *vertex_keywords[] = {
    "Enter","Exit","Run","Stop","Import","Const","Type","Var","Func","Proc","Class","Record","Extends",
    "Private","Public","Virtual","Override","If","Then","Else","For","To","Downto","Do","While","Repeat",
    "Until","With","Attempt","Recover","Break","Continue","New","Dispose","Asm","Absolute","Print","Input",
    "SizeOf","OffsetOf","Array","Of","End","And","Or","Xor","Not","Div","Mod","Shl","Shr","Constructor",
    "Destructor","True","False", NULL
};

static const char *keyword_lookalike(const char *ident) {
    if (!ident) return NULL;
    for (int i = 0; vertex_keywords[i]; i++)
        if (ci_equal(ident, vertex_keywords[i]) && strcmp(ident, vertex_keywords[i]) != 0)
            return vertex_keywords[i];
    return NULL;
}

/* print "  12 | source text" and a caret under column col */
static void show_source_line(const char *file, int line, int col) {
    if (!file || line < 1) return;
    FILE *f = fopen(file, "rb");
    if (!f) return;
    char buf[1024];
    int ln = 0;
    while (fgets(buf, sizeof(buf), f)) {
        ln++;
        if (ln != line) continue;
        size_t n = strlen(buf);
        while (n > 0 && (buf[n-1] == '\n' || buf[n-1] == '\r')) buf[--n] = '\0';
        fprintf(stderr, "  %5d | %s\n", line, buf);
        if (col > 0) {
            fprintf(stderr, "        | ");
            for (int i = 1; i < col && i <= (int)n; i++) fputc(buf[i-1] == '\t' ? '\t' : ' ', stderr);
            fprintf(stderr, "^\n");
        }
        break;
    }
    fclose(f);
}

static void error_limit(void) {
    error_count++;
    if (error_count > 40) {
        fprintf(stderr, "Too many errors; stopping.\n");
        exit(1);
    }
}

static void parse_error(Parser *p, const char *fmt, ...) {
    error_limit();
    if (p->current) {
        fprintf(stderr, "Error in %s at line %d: ",
                p->current->filename ? p->current->filename : "<unknown>",
                p->current->line);
        va_list ap;
        va_start(ap, fmt);
        vfprintf(stderr, fmt, ap);
        va_end(ap);
        if (p->current->type == TOK_IDENT && p->current->value)
            fprintf(stderr, " (found identifier '%s')", p->current->value);
        else if (p->current->type == TOK_STRING && p->current->value)
            fprintf(stderr, " (found string \"%s\")", p->current->value);
        else if (p->current->type == TOK_NUMBER && p->current->value)
            fprintf(stderr, " (found number %s)", p->current->value);
        else
            fprintf(stderr, " (found %s)", token_name(p->current->type));
        fprintf(stderr, "\n");
        show_source_line(p->current->filename, p->current->line, p->current->col);
        if (p->current->type == TOK_IDENT) {
            const char *kw = keyword_lookalike(p->current->value);
            if (kw) fprintf(stderr, "        hint: Vertex keywords are case-sensitive. Did you mean '%s'?\n", kw);
        }
        if (p->current->type == TOK_COLON && p->lex->src[p->lex->pos] == '=')
            fprintf(stderr, "        hint: Vertex assigns with '<-', not ':='. Example:  x <- 5;\n");
    } else {
        fprintf(stderr, "Error: ");
        va_list ap;
        va_start(ap, fmt);
        vfprintf(stderr, fmt, ap);
        va_end(ap);
        fprintf(stderr, "\n");
    }
}

/* the previous statement never got its ';' - blame the line where it ends */
static void report_missing_semicolon(Parser *p) {
    error_limit();
    fprintf(stderr, "Error in %s at line %d: missing ';' at the end of this statement\n",
            p->prev_file ? p->prev_file : "<unknown>", p->prev_line);
    show_source_line(p->prev_file, p->prev_line, p->prev_col_end);
    fprintf(stderr, "        hint: every statement ends with ';' (it is optional only right before Else).\n");
}

/* ================== Parser ================== */

static void advance(Parser *p) {
    if (p->current && p->current->type != TOK_EOF) {
        p->prev_line = p->current->line;
        p->prev_col_end = p->current->col_end;
        free(p->prev_file);
        p->prev_file = p->current->filename ? strdup(p->current->filename) : NULL;
    }
    free_token(p->current);
    p->current = get_token(p->lex);
}

static void expect(Parser *p, TokenType type, const char *msg) {
    if (p->current->type != type) {
        if (type == TOK_SEMICOLON && p->prev_file && p->current->filename &&
            p->prev_line > 0 && p->prev_line < p->current->line &&
            strcmp(p->prev_file, p->current->filename) == 0 &&
            p->current->type != TOK_EOF) {
            report_missing_semicolon(p);
            return;                 /* carry on as if the ';' had been typed */
        }
        parse_error(p, "expected %s", msg);
        while (p->current->type != TOK_EOF &&
               p->current->type != TOK_SEMICOLON &&
               p->current->type != TOK_RUN &&
               p->current->type != TOK_STOP &&
               p->current->type != TOK_END) {
            advance(p);
        }
        if (p->current->type == TOK_SEMICOLON ||
            p->current->type == TOK_RUN ||
            p->current->type == TOK_STOP ||
            p->current->type == TOK_END) {
            advance(p);
        }
    } else {
        advance(p);
    }
}

static int match(Parser *p, TokenType type) {
    if (p->current->type == type) {
        advance(p);
        return 1;
    }
    return 0;
}

static void expect_stmt_end(Parser *p) {
    if (p->current->type == TOK_ELSE)
        return;
    expect(p, TOK_SEMICOLON, "';'");
}

/* Forward declarations */
static ASTNode *parse_block(Parser *p);
static ASTNode *parse_statement(Parser *p);
static ASTNode *parse_expression(Parser *p);
static ASTNode *parse_type(Parser *p);
static ASTNode *parse_primary(Parser *p);
static ASTNode *parse_binop(Parser *p, int min_prec);
static ASTNode *parse_class_body(Parser *p, char *class_name, char *base_name);
static char *parse_class_header_base(Parser *p);

/* ---------- class header: Class(TBase) / Class Extends TBase ---------- */
static char *parse_class_header_base(Parser *p) {
    char *base = NULL;
    if (match(p, TOK_EXTENDS)) {
        if (p->current->type == TOK_IDENT) {
            base = strdup(p->current->value);
            advance(p);
        } else {
            parse_error(p, "expected base class name after Extends");
        }
    } else if (p->current->type == TOK_LPAREN) {
        advance(p);
        while (p->current->type != TOK_RPAREN && p->current->type != TOK_EOF) {
            if (p->current->type == TOK_IDENT) {
                if (!base) base = strdup(p->current->value);
                advance(p);
            } else break;
            if (p->current->type == TOK_COMMA) advance(p);
            else break;
        }
        expect(p, TOK_RPAREN, "')' after base class name");
    }
    return base;
}

static int cur_is_ident2(Parser *p, const char *a, const char *b) {
    return p->current->type == TOK_IDENT && p->current->value &&
           (strcmp(p->current->value, a) == 0 || strcmp(p->current->value, b) == 0);
}

/* Look one token ahead without consuming anything. */
static TokenType peek_type(Parser *p) {
    Lexer copy = *p->lex;
    copy.filename_owned = 0;
    Token *t = get_token(&copy);
    TokenType ty = t->type;
    free(t->value); free(t->filename); free(t);
    return ty;
}

/* ---------- parse_class_body ---------- */
static ASTNode *parse_class_body(Parser *p, char *class_name, char *base_name) {
    ASTNode *fields = NULL, *methods = NULL, *tail_f = NULL, *tail_m = NULL;
    int vis = 0;                     /* 0 public, 1 private, 2 protected */
    int pend_virtual = 0, pend_override = 0, pend_abstract = 0;

    while (p->current->type != TOK_END && p->current->type != TOK_EOF) {
        if (p->current->type == TOK_PRIVATE) { vis = 1; advance(p); continue; }
        if (p->current->type == TOK_PUBLIC)  { vis = 0; advance(p); continue; }
        if (cur_is_ident2(p, "Protected", "protected")) { vis = 2; advance(p); continue; }
        if (cur_is_ident2(p, "Published", "published")) { vis = 0; advance(p); continue; }
        if (cur_is_ident2(p, "strict", "Strict")) { advance(p); continue; }
        if (p->current->type == TOK_VIRTUAL)  { pend_virtual = 1;  advance(p); continue; }
        if (p->current->type == TOK_OVERRIDE) { pend_override = 1; advance(p); continue; }
        if (cur_is_ident2(p, "Abstract", "abstract")) { pend_abstract = 1; advance(p); continue; }

        /* Property Name: Type [read X] [write Y]; */
        if (cur_is_ident2(p, "Property", "property")) {
            advance(p);
            if (p->current->type != TOK_IDENT) {
                parse_error(p, "expected property name after Property");
                continue;
            }
            char *name = strdup(p->current->value);
            advance(p);
            expect(p, TOK_COLON, "':'");
            ASTNode *type = parse_type(p);
            char *rd = NULL, *wr = NULL;
            while (p->current->type != TOK_SEMICOLON &&
                   p->current->type != TOK_EOF &&
                   p->current->type != TOK_END) {
                if (cur_is_ident2(p, "read", "Read")) {
                    advance(p);
                    if (p->current->type == TOK_IDENT) { rd = strdup(p->current->value); advance(p); }
                } else if (cur_is_ident2(p, "write", "Write")) {
                    advance(p);
                    if (p->current->type == TOK_IDENT) { wr = strdup(p->current->value); advance(p); }
                } else {
                    advance(p);
                }
            }
            expect(p, TOK_SEMICOLON, "';'");
            ASTNode *prop = new_node(NODE_PROPERTY, p->current->line, p->current->filename);
            prop->data.property.name = name;
            prop->data.property.type_expr = type;
            prop->data.property.read = rd;
            prop->data.property.write = wr;
            prop->data.property.vis = vis;
            if (!fields) fields = prop; else tail_f->next = prop;
            tail_f = prop;
            continue;
        }

        if (p->current->type == TOK_IDENT) {
            char *names[32];
            int nn = 0;
            names[nn++] = strdup(p->current->value);
            advance(p);
            while (p->current->type == TOK_COMMA && nn < 32) {
                advance(p);
                if (p->current->type != TOK_IDENT) break;
                names[nn++] = strdup(p->current->value);
                advance(p);
            }
            if (p->current->type == TOK_COLON) {
                advance(p);
                ASTNode *type = parse_type(p);
                ASTNode *dflt = NULL;
                if (p->current->type == TOK_EQUALS) {
                    advance(p);
                    dflt = parse_expression(p);
                }
                expect(p, TOK_SEMICOLON, "';'");
                while (p->current->type == TOK_SEMICOLON) advance(p);
                for (int i = 0; i < nn; i++) {
                    ASTNode *field = new_node(NODE_VAR_DECL, p->current->line, p->current->filename);
                    field->data.decl.name = names[i];
                    field->data.decl.type_expr = type;
                    field->data.decl.value = dflt;
                    field->data.decl.flags = dflt ? 2 : 0;
                    field->data.decl.vis = vis;
                    if (!fields) fields = field; else tail_f->next = field;
                    tail_f = field;
                }
                pend_virtual = pend_override = pend_abstract = 0;
            } else {
                parse_error(p, "unexpected '%s' in class '%s' (expected field 'name: Type;' or a method)", names[0], class_name);
                for (int i = 0; i < nn; i++) free(names[i]);
                advance(p);
                continue;
            }
        }
        else if (p->current->type == TOK_FUNC || p->current->type == TOK_PROC ||
                 p->current->type == TOK_CONSTRUCTOR || p->current->type == TOK_DESTRUCTOR) {

            int is_func = (p->current->type == TOK_FUNC);
            int is_ctor = (p->current->type == TOK_CONSTRUCTOR);
            int is_dtor = (p->current->type == TOK_DESTRUCTOR);
            int m_virtual = pend_virtual, m_override = pend_override, m_abstract = pend_abstract;
            pend_virtual = pend_override = pend_abstract = 0;
            advance(p);

            while (p->current->type == TOK_VIRTUAL || p->current->type == TOK_OVERRIDE) {
                if (p->current->type == TOK_VIRTUAL) m_virtual = 1; else m_override = 1;
                advance(p);
            }

            char *name = NULL;
            if (p->current->type == TOK_IDENT) {
                name = strdup(p->current->value);
                advance(p);
            } else if (is_ctor) {
                name = strdup("Create");
            } else if (is_dtor) {
                name = strdup("Destroy");
            } else {
                parse_error(p, "expected method name in class '%s'", class_name);
                break;
            }

            ASTNode *params = NULL, *param_tail = NULL;
            if (p->current->type == TOK_LPAREN) {
                advance(p);
                while (p->current->type != TOK_RPAREN) {
                    int is_ref = 0;
                    if (match(p, TOK_VAR)) is_ref = 1;
                    if (p->current->type != TOK_IDENT) {
                        parse_error(p, "expected parameter name");
                        break;
                    }
                    char *pname = strdup(p->current->value);
                    advance(p);
                    expect(p, TOK_COLON, "':'");
                    ASTNode *ptype = parse_type(p);
                    ASTNode *param = new_node(NODE_VAR_DECL, p->current->line, p->current->filename);
                    param->data.decl.name = pname;
                    param->data.decl.type_expr = ptype;
                    param->data.decl.value = (ASTNode*)(intptr_t)is_ref;
                    if (!params) params = param;
                    else param_tail->next = param;
                    param_tail = param;
                    if (p->current->type == TOK_SEMICOLON) advance(p);
                    else break;
                }
                expect(p, TOK_RPAREN, "')'");
            }

            ASTNode *ret_type = NULL;
            if (is_func) {
                expect(p, TOK_COLON, "':'");
                ret_type = parse_type(p);
            }
            while (p->current->type == TOK_VIRTUAL || p->current->type == TOK_OVERRIDE) {
                if (p->current->type == TOK_VIRTUAL) m_virtual = 1; else m_override = 1;
                advance(p);
            }
            expect(p, TOK_SEMICOLON, "';'");
            /* suffix modifiers:  Proc Speak; Virtual;   Proc Speak; Override;   ...; Abstract; */
            for (;;) {
                int is_mod = (p->current->type == TOK_VIRTUAL || p->current->type == TOK_OVERRIDE ||
                              cur_is_ident2(p, "Abstract", "abstract"));
                if (is_mod && peek_type(p) == TOK_SEMICOLON) {
                    if (p->current->type == TOK_VIRTUAL) m_virtual = 1;
                    else if (p->current->type == TOK_OVERRIDE) m_override = 1;
                    else m_abstract = 1;
                    advance(p);
                    advance(p);
                } else if (p->current->type == TOK_SEMICOLON) {
                    advance(p);
                } else break;
            }

            ASTNode *method = new_node(is_func ? NODE_FUNC_DECL : NODE_PROC_DECL, p->current->line, p->current->filename);
            if (is_ctor) {
                method->data.func.name = strdup("Constructor");
                free(name);
                name = NULL;
            } else if (is_dtor) {
                method->data.func.name = strdup("Destructor");
                free(name);
                name = NULL;
            } else {
                method->data.func.name = name;
                name = NULL;
            }
            method->data.func.params = params;
            method->data.func.return_type = ret_type;
            method->data.func.body = NULL;
            method->data.func.is_method = 1;
            method->data.func.class_name = strdup(class_name);
            method->data.func.is_virtual = m_virtual;
            method->data.func.is_override = m_override;
            method->data.func.is_abstract = m_abstract;
            method->data.func.vis = vis;

            if (!methods) methods = method;
            else tail_m->next = method;
            tail_m = method;
        }
        else {
            parse_error(p, "unexpected token in class body of '%s' (found %s)", class_name, token_name(p->current->type));
            advance(p);
        }
    }

    expect(p, TOK_END, "End");

    ASTNode *class_node = new_node(NODE_CLASS_DECL, p->current->line, p->current->filename);
    class_node->data.class.name = strdup(class_name);
    class_node->data.class.fields = fields;
    class_node->data.class.methods = methods;
    class_node->data.class.extends = NULL;
    class_node->data.class.base = base_name;
    return class_node;
}


/* Var section: names may be comma separated, optional "= init" or "Absolute addr". */
static void parse_var_section(Parser *p, ASTNode **head, ASTNode **tail) {
    while (p->current->type == TOK_IDENT) {
        char *names[32];
        int nn = 0, line = p->current->line;
        char *fn = p->current->filename ? strdup(p->current->filename) : NULL;
        names[nn++] = strdup(p->current->value);
        advance(p);
        while (p->current->type == TOK_COMMA && nn < 32) {
            advance(p);
            if (p->current->type != TOK_IDENT) break;
            names[nn++] = strdup(p->current->value);
            advance(p);
        }
        expect(p, TOK_COLON, "':'");
        ASTNode *type = parse_type(p);
        ASTNode *val = NULL;
        int flags = 0;
        if (match(p, TOK_ABSOLUTE)) { val = parse_expression(p); flags = 1; }
        else if (p->current->type == TOK_EQUALS) { advance(p); val = parse_expression(p); flags = 2; }
        expect(p, TOK_SEMICOLON, "';'");
        for (int i = 0; i < nn; i++) {
            ASTNode *v = new_node(NODE_VAR_DECL, line, fn);
            v->data.decl.name = names[i];
            v->data.decl.type_expr = type;
            v->data.decl.value = val;
            v->data.decl.flags = flags;
            if (!*head) *head = v; else (*tail)->next = v;
            *tail = v;
        }
        free(fn);
    }
}

/* ---------- parse_type ---------- */
static ASTNode *parse_type(Parser *p) {
    ASTNode *type = NULL;
    switch (p->current->type) {
        case TOK_ARRAY: {
            advance(p);
            expect(p, TOK_LBRACKET, "'['");
            ASTNode *low = parse_expression(p);
            expect(p, TOK_DOTDOT, "'..'");
            ASTNode *high = parse_expression(p);
            expect(p, TOK_RBRACKET, "']'");
            if (match(p, TOK_OF)) { }
            ASTNode *base = parse_type(p);
            type = new_node(NODE_ARRAY_TYPE, p->current->line, p->current->filename);
            type->data.array_type.low = low;
            type->data.array_type.high = high;
            type->data.array_type.base = base;
            break;
        }
        case TOK_CARET: {
            advance(p);
            ASTNode *base = parse_type(p);
            type = new_node(NODE_POINTER_TYPE, p->current->line, p->current->filename);
            type->data.pointer_type.base = base;
            break;
        }
        case TOK_RECORD: {
            advance(p);
            ASTNode *fields = NULL, *tail = NULL;
            while (p->current->type != TOK_END) {
                char *fname = strdup(p->current->value);
                advance(p);
                expect(p, TOK_COLON, "':'");
                ASTNode *ftype = parse_type(p);
                expect(p, TOK_SEMICOLON, "';'");
                ASTNode *field = new_node(NODE_VAR_DECL, p->current->line, p->current->filename);
                field->data.decl.name = fname;
                field->data.decl.type_expr = ftype;
                if (!fields) fields = field;
                else tail->next = field;
                tail = field;
            }
            expect(p, TOK_END, "End");
            type = new_node(NODE_RECORD_DECL, p->current->line, p->current->filename);
            type->data.record.fields = fields;
            break;
        }
        case TOK_CLASS: {
            advance(p);
            char *name = strdup("AnonymousClass");
            if (p->current->type == TOK_IDENT) {
                free(name);
                name = strdup(p->current->value);
                advance(p);
            }
            char *cls_base = parse_class_header_base(p);
                    type = parse_class_body(p, name, cls_base);
            free(name);
            break;
        }
        case TOK_IDENT: {
            char *name = strdup(p->current->value);
            advance(p);
            type = new_node(NODE_SIMPLE_TYPE, p->current->line, p->current->filename);
            type->data.simple_type.name = name;
            break;
        }
        case TOK_PROC:
        case TOK_FUNC: {
            int is_func = (p->current->type == TOK_FUNC);
            advance(p);
            ASTNode *params = NULL, *param_tail = NULL;
            if (p->current->type == TOK_LPAREN) {
                advance(p);
                while (p->current->type != TOK_RPAREN) {
                    int is_ref = 0;
                    if (match(p, TOK_VAR)) is_ref = 1;
                    if (p->current->type != TOK_IDENT) {
                        parse_error(p, "expected parameter name in procedure/function type");
                        break;
                    }
                    char *pname = strdup(p->current->value);
                    advance(p);
                    expect(p, TOK_COLON, "':'");
                    ASTNode *ptype = parse_type(p);
                    ASTNode *param = new_node(NODE_VAR_DECL, p->current->line, p->current->filename);
                    param->data.decl.name = pname;
                    param->data.decl.type_expr = ptype;
                    param->data.decl.value = (ASTNode*)(intptr_t)is_ref;
                    if (!params) params = param;
                    else param_tail->next = param;
                    param_tail = param;
                    if (p->current->type == TOK_SEMICOLON) advance(p);
                    else break;
                }
                expect(p, TOK_RPAREN, "')'");
            }
            ASTNode *ret = NULL;
            if (is_func) {
                expect(p, TOK_COLON, "':' after function type parameters");
                ret = parse_type(p);
            }
            type = new_node(is_func ? NODE_FUNC_TYPE : NODE_PROC_TYPE, p->current->line, p->current->filename);
            type->data.proc_type.params = params;
            type->data.proc_type.return_type = ret;
            break;
        }
        default:
            parse_error(p, "expected a type");
            type = new_node(NODE_SIMPLE_TYPE, p->current->line, p->current->filename);
            type->data.simple_type.name = strdup("int");
    }
    return type;
}

/* ---------- parse_expression ---------- */
static int binop_prec(TokenType op) {
    switch (op) {
        case TOK_OR: return 1;
        case TOK_AND: case TOK_XOR: return 2;
        case TOK_EQ: case TOK_EQUALS: case TOK_NEQ:
        case TOK_LT: case TOK_GT: case TOK_LE: case TOK_GE: return 3;
        case TOK_SHL: case TOK_SHR: return 4;
        case TOK_PLUS: case TOK_MINUS: return 5;
        case TOK_STAR: case TOK_SLASH: case TOK_DIV: case TOK_MOD: return 6;
        default: return 0;
    }
}

static ASTNode *parse_primary(Parser *p) {
    ASTNode *node = NULL;
    switch (p->current->type) {
        case TOK_NUMBER: {
            node = new_node(NODE_NUMBER, p->current->line, p->current->filename);
            node->data.number.value = strdup(p->current->value);
            advance(p);
            break;
        }
        case TOK_REAL: {
            node = new_node(NODE_REAL, p->current->line, p->current->filename);
            node->data.number.value = strdup(p->current->value);
            advance(p);
            break;
        }
        case TOK_STRING: {
            node = new_node(NODE_STRING, p->current->line, p->current->filename);
            node->data.string.value = strdup(p->current->value);
            advance(p);
            break;
        }
        case TOK_TRUE: {
            node = new_node(NODE_NUMBER, p->current->line, p->current->filename);
            node->data.number.value = strdup("true");
            advance(p);
            break;
        }
        case TOK_FALSE: {
            node = new_node(NODE_NUMBER, p->current->line, p->current->filename);
            node->data.number.value = strdup("false");
            advance(p);
            break;
        }
        case TOK_IDENT: {
            node = new_node(NODE_VAR, p->current->line, p->current->filename);
            node->data.var.name = strdup(p->current->value);
            advance(p);
            while (1) {
                if (p->current->type == TOK_LBRACKET) {
                    advance(p);
                    ASTNode *idx = parse_expression(p);
                    expect(p, TOK_RBRACKET, "']'");
                    ASTNode *arr = new_node(NODE_ARRAY_INDEX, p->current->line, p->current->filename);
                    arr->data.array_index.array_expr = node;
                    arr->data.array_index.index_expr = idx;
                    node = arr;
                } else if (p->current->type == TOK_DOT) {
                    advance(p);
                    char *field = strdup(p->current->value);
                    advance(p);
                    ASTNode *rec = new_node(NODE_RECORD_FIELD, p->current->line, p->current->filename);
                    rec->data.record_field.record_expr = node;
                    rec->data.record_field.field = field;
                    node = rec;
                } else if (p->current->type == TOK_CARET) {
                    advance(p);
                    ASTNode *deref = new_node(NODE_POINTER_DEREF, p->current->line, p->current->filename);
                    deref->data.pointer_deref.ptr_expr = node;
                    node = deref;
                } else if (p->current->type == TOK_LPAREN) {
                    advance(p);
                    ASTNode *args = NULL, *arg_tail = NULL;
                    while (p->current->type != TOK_RPAREN) {
                        ASTNode *a = parse_expression(p);
                        if (!args) args = a;
                        else arg_tail->next = a;
                        arg_tail = a;
                        if (p->current->type == TOK_COMMA) advance(p);
                        else break;
                    }
                    expect(p, TOK_RPAREN, "')'");
                    ASTNode *call = new_node(NODE_CALL, p->current->line, p->current->filename);
                    call->data.call.func = node;
                    call->data.call.args = args;
                    node = call;
                } else {
                    break;
                }
            }
            break;
        }
        case TOK_AT: {
            advance(p);
            ASTNode *operand = parse_primary(p);
            ASTNode *addr = new_node(NODE_UNOP, p->current->line, p->current->filename);
            addr->data.unop.op = TOK_AT;
            addr->data.unop.operand = operand;
            node = addr;
            break;
        }
        case TOK_NOT: {
            advance(p);
            ASTNode *operand = parse_primary(p);
            ASTNode *un = new_node(NODE_UNOP, p->current->line, p->current->filename);
            un->data.unop.op = TOK_NOT;
            un->data.unop.operand = operand;
            node = un;
            break;
        }
        case TOK_MINUS: {
            advance(p);
            ASTNode *operand = parse_primary(p);
            ASTNode *un = new_node(NODE_UNOP, p->current->line, p->current->filename);
            un->data.unop.op = TOK_MINUS;
            un->data.unop.operand = operand;
            node = un;
            break;
        }
        case TOK_NEW: {
            advance(p);
            expect(p, TOK_LPAREN, "'('");
            char *class_name = strdup(p->current->value);
            advance(p);
            ASTNode *args = NULL, *arg_tail = NULL;
            while (p->current->type != TOK_RPAREN) {
                if (p->current->type == TOK_COMMA) advance(p);
                ASTNode *a = parse_expression(p);
                if (!args) args = a;
                else arg_tail->next = a;
                arg_tail = a;
                if (p->current->type == TOK_COMMA) advance(p);
                else break;
            }
            expect(p, TOK_RPAREN, "')'");
            ASTNode *new_expr = new_node(NODE_NEW, p->current->line, p->current->filename);
            new_expr->data.new_stmt.class_name = class_name;
            new_expr->data.new_stmt.args = args;
            node = new_expr;
            break;
        }
        case TOK_SIZEOF: {
            advance(p);
            expect(p, TOK_LPAREN, "'('");
            ASTNode *te = NULL;
            char *tname = NULL;
            if (p->current->type == TOK_IDENT) {
                tname = strdup(p->current->value);
                advance(p);
            } else {
                te = parse_type(p);
            }
            expect(p, TOK_RPAREN, "')'");
            node = new_node(NODE_SIZEOF, p->current->line, p->current->filename);
            node->data.size_offset.type_expr = te;
            node->data.size_offset.type_name = tname;
            node->data.size_offset.field_name = NULL;
            break;
        }
        case TOK_LPAREN: {
            advance(p);
            node = parse_expression(p);
            expect(p, TOK_RPAREN, "')'");
            break;
        }
        default:
            parse_error(p, "unexpected token in expression");
            node = new_node(NODE_NUMBER, p->current->line, p->current->filename);
            node->data.number.value = strdup("0");
    }
    return node;
}

static ASTNode *parse_binop(Parser *p, int min_prec) {
    ASTNode *left = parse_primary(p);
    while (1) {
        TokenType op = p->current->type;
        int prec = binop_prec(op);
        if (prec < min_prec) break;
        advance(p);
        ASTNode *right = parse_binop(p, prec + 1);
        ASTNode *bin = new_node(NODE_BINOP, p->current->line, p->current->filename);
        bin->data.binop.left = left;
        bin->data.binop.right = right;
        bin->data.binop.op = op;
        left = bin;
    }
    return left;
}

static ASTNode *parse_expression(Parser *p) {
    return parse_binop(p, 1);
}

/* ---------- parse_statement ---------- */
static ASTNode *parse_statement(Parser *p) {
    ASTNode *stmt = NULL;
    switch (p->current->type) {
        case TOK_BREAK:
            advance(p);
            expect_stmt_end(p);
            stmt = new_node(NODE_BREAK, p->current->line, p->current->filename);
            break;

        case TOK_CONTINUE:
            advance(p);
            expect_stmt_end(p);
            stmt = new_node(NODE_CONTINUE, p->current->line, p->current->filename);
            break;

        case TOK_RUN: {
            advance(p);
            stmt = parse_block(p);
            match(p, TOK_SEMICOLON);
            break;
        }

        case TOK_IF: {
            advance(p);
            ASTNode *cond = parse_expression(p);
            expect(p, TOK_THEN, "Then");
            ASTNode *then_stmt = parse_statement(p);
            ASTNode *else_stmt = NULL;
            if (match(p, TOK_ELSE)) {
                else_stmt = parse_statement(p);
            }
            stmt = new_node(NODE_IF, p->current->line, p->current->filename);
            stmt->data.if_stmt.cond = cond;
            stmt->data.if_stmt.then_stmt = then_stmt;
            stmt->data.if_stmt.else_stmt = else_stmt;
            break;
        }

        case TOK_FOR: {
            advance(p);
            char *var = strdup(p->current->value);
            advance(p);
            expect(p, TOK_ASSIGN, "'<-'");
            ASTNode *start = parse_expression(p);
            int downto = 0;
            if (match(p, TOK_TO)) downto = 0;
            else if (match(p, TOK_DOWNTO)) downto = 1;
            else {
                parse_error(p, "expected To or Downto");
                break;
            }
            ASTNode *end = parse_expression(p);
            expect(p, TOK_DO, "Do");
            ASTNode *body = parse_statement(p);
            match(p, TOK_SEMICOLON);
            stmt = new_node(NODE_FOR, p->current->line, p->current->filename);
            stmt->data.for_stmt.var = var;
            stmt->data.for_stmt.start = start;
            stmt->data.for_stmt.end = end;
            stmt->data.for_stmt.downto = downto;
            stmt->data.for_stmt.body = body;
            break;
        }

        case TOK_WHILE: {
            advance(p);
            ASTNode *cond = parse_expression(p);
            expect(p, TOK_DO, "Do");
            ASTNode *body = parse_statement(p);
            match(p, TOK_SEMICOLON);
            stmt = new_node(NODE_WHILE, p->current->line, p->current->filename);
            stmt->data.while_stmt.cond = cond;
            stmt->data.while_stmt.body = body;
            break;
        }

        case TOK_REPEAT: {
            advance(p);
            ASTNode *body_head = NULL, *body_tail = NULL;
            while (p->current->type != TOK_UNTIL) {
                ASTNode *s = parse_statement(p);
                if (!body_head) body_head = s;
                else body_tail->next = s;
                body_tail = s;
            }
            expect(p, TOK_UNTIL, "Until");
            ASTNode *cond = parse_expression(p);
            expect(p, TOK_SEMICOLON, "';'");
            stmt = new_node(NODE_REPEAT, p->current->line, p->current->filename);
            stmt->data.repeat_stmt.body = body_head;
            stmt->data.repeat_stmt.cond = cond;
            break;
        }

        case TOK_WITH: {
            advance(p);
            ASTNode *expr = parse_expression(p);
            expect(p, TOK_DO, "Do");
            ASTNode *body = parse_statement(p);
            match(p, TOK_SEMICOLON);
            stmt = new_node(NODE_WITH, p->current->line, p->current->filename);
            stmt->data.with_stmt.expr = expr;
            stmt->data.with_stmt.body = body;
            break;
        }

        case TOK_ATTEMPT: {
            advance(p);
            ASTNode *body_head = NULL, *body_tail = NULL;
            while (p->current->type != TOK_RECOVER && p->current->type != TOK_STOP) {
                ASTNode *s = parse_statement(p);
                if (!body_head) body_head = s;
                else body_tail->next = s;
                body_tail = s;
            }
            char *err_var = NULL;
            ASTNode *recover_body = NULL;
            if (match(p, TOK_RECOVER)) {
                if (match(p, TOK_WITH)) {
                    err_var = strdup(p->current->value);
                    advance(p);
                }
                recover_body = parse_block(p);
            }
            expect(p, TOK_STOP, "Stop");
            expect(p, TOK_SEMICOLON, "';'");
            stmt = new_node(NODE_ATTEMPT, p->current->line, p->current->filename);
            stmt->data.attempt.body = body_head;
            stmt->data.attempt.err_var = err_var;
            stmt->data.attempt.recover = recover_body;
            break;
        }

        case TOK_PRINT: {
            advance(p);
            expect(p, TOK_LPAREN, "'('");
            ASTNode *args = NULL, *arg_tail = NULL;
            while (p->current->type != TOK_RPAREN) {
                ASTNode *expr = parse_expression(p);
                if (!args) args = expr;
                else arg_tail->next = expr;
                arg_tail = expr;
                if (p->current->type == TOK_COMMA) advance(p);
                else break;
            }
            expect(p, TOK_RPAREN, "')'");
            expect_stmt_end(p);
            stmt = new_node(NODE_PRINT, p->current->line, p->current->filename);
            stmt->data.print.expr = args;
            break;
        }

        case TOK_INPUT: {
            advance(p);
            expect(p, TOK_LPAREN, "'('");
            ASTNode *var = parse_expression(p);
            if (var->type != NODE_VAR && var->type != NODE_ARRAY_INDEX &&
                var->type != NODE_RECORD_FIELD && var->type != NODE_POINTER_DEREF) {
                parse_error(p, "Input requires a variable");
                break;
            }
            expect(p, TOK_RPAREN, "')'");
            expect_stmt_end(p);
            stmt = new_node(NODE_INPUT, p->current->line, p->current->filename);
            stmt->data.input_var.var = var;
            break;
        }

        case TOK_ASM: {
            advance(p);
            char *code = strdup(p->current->value);
            advance(p);
            expect_stmt_end(p);
            stmt = new_node(NODE_ASM, p->current->line, p->current->filename);
            stmt->data.asm.code = code;
            break;
        }

        case TOK_DISPOSE: {
            advance(p);
            expect(p, TOK_LPAREN, "'('");
            ASTNode *expr = parse_expression(p);
            expect(p, TOK_RPAREN, "')'");
            expect_stmt_end(p);
            stmt = new_node(NODE_DISPOSE, p->current->line, p->current->filename);
            stmt->data.dispose.ptr = expr;
            break;
        }

        case TOK_IDENT: {
            {
                const char *kw = keyword_lookalike(p->current->value);
                if (kw) {
                    TokenType nt = peek_type(p);
                    if (nt != TOK_ASSIGN && nt != TOK_DOT && nt != TOK_LBRACKET && nt != TOK_CARET) {
                        parse_error(p, "'%s' is not a Vertex keyword", p->current->value);
                        while (p->current->type != TOK_SEMICOLON && p->current->type != TOK_STOP &&
                               p->current->type != TOK_EOF) advance(p);
                        if (p->current->type == TOK_SEMICOLON) advance(p);
                        stmt = new_node(NODE_EMPTY, p->current->line, p->current->filename);
                        break;
                    }
                }
            }
            if (p->current->value && strcmp(p->current->value, "Inherited") == 0) {
                int iline = p->current->line;
                char *ifile = p->current->filename ? strdup(p->current->filename) : NULL;
                advance(p);
                char *mname = NULL;
                ASTNode *iargs = NULL, *itail = NULL;
                if (p->current->type == TOK_IDENT) { mname = strdup(p->current->value); advance(p); }
                if (p->current->type == TOK_LPAREN) {
                    advance(p);
                    while (p->current->type != TOK_RPAREN && p->current->type != TOK_EOF) {
                        ASTNode *a = parse_expression(p);
                        if (!iargs) iargs = a; else itail->next = a;
                        itail = a;
                        if (p->current->type == TOK_COMMA) advance(p); else break;
                    }
                    expect(p, TOK_RPAREN, "')'");
                }
                expect_stmt_end(p);
                stmt = new_node(NODE_INHERITED, iline, ifile);
                stmt->data.new_stmt.class_name = mname;
                stmt->data.new_stmt.args = iargs;
                stmt->data.new_stmt.var = NULL;
                free(ifile);
                break;
            }
            ASTNode *expr = parse_expression(p);
            if (expr && expr->type == NODE_BINOP &&
                (expr->data.binop.op == TOK_EQUALS || expr->data.binop.op == TOK_EQ) &&
                p->current->type == TOK_SEMICOLON) {
                parse_error(p, "'=' compares two values; to assign, use '<-' (for example  x <- 5;)");
            }
            if (p->current->type == TOK_ASSIGN) {
                advance(p);
                ASTNode *rhs = parse_expression(p);
                expect_stmt_end(p);
                stmt = new_node(NODE_ASSIGN, p->current->line, p->current->filename);
                stmt->data.assign.lvalue = expr;
                stmt->data.assign.expr = rhs;
            } else {
                expect_stmt_end(p);
                stmt = new_node(NODE_EXPR_STMT, p->current->line, p->current->filename);
                stmt->data.expr_stmt.expr = expr;
            }
            break;
        }

        default: {
            parse_error(p, "unexpected token in statement");
            advance(p);
            stmt = new_node(NODE_EMPTY, p->current->line, p->current->filename);
        }
    }
    return stmt;
}

/* ---------- parse_block ---------- */
static ASTNode *parse_block(Parser *p) {
    ASTNode *head = NULL, *tail = NULL;
    while (p->current->type != TOK_STOP && p->current->type != TOK_EOF) {
        ASTNode *stmt = parse_statement(p);
        if (!head) head = stmt;
        else tail->next = stmt;
        tail = stmt;
    }
    expect(p, TOK_STOP, "Stop");
    ASTNode *block = new_node(NODE_BLOCK, p->current->line, p->current->filename);
    block->data.block.stmt_list = head;
    return block;
}

/* ---------- parse_program ---------- */
static ASTNode *parse_program(Parser *p) {
    ASTNode *head = NULL, *tail = NULL;

    while (p->current->type != TOK_ENTER && p->current->type != TOK_EOF) {
        ASTNode *decl = NULL;

        if (p->current->type == TOK_IDENT && p->current->value &&
            (strcmp(p->current->value, "Unit") == 0 || strcmp(p->current->value, "EndUnit") == 0)) {
            int is_begin = (strcmp(p->current->value, "Unit") == 0);
            advance(p);
            char *uname = NULL;
            if (is_begin) {
                if (p->current->type == TOK_IDENT) { uname = strdup(p->current->value); advance(p); }
                else parse_error(p, "expected a unit name after Unit");
            }
            expect(p, TOK_SEMICOLON, "';'");
            decl = new_node(is_begin ? NODE_UNIT_BEGIN : NODE_UNIT_END, p->current->line, p->current->filename);
            decl->data.import.path = uname;
        }
        else if (p->current->type == TOK_IMPORT) {
            advance(p);
            char *path = NULL;
            if (p->current->type == TOK_LT) {
                const char *src = p->lex->src;
                int pos = p->lex->pos;
                int start = pos;
                while (src[pos] && src[pos] != '>') pos++;
                if (src[pos] != '>') {
                    parse_error(p, "unmatched '<' in import");
                    break;
                }
                char *name = malloc(pos - start + 1);
                strncpy(name, src + start, pos - start);
                name[pos - start] = '\0';
                {
                    size_t plen = strlen(name) + 4; /* < + name + > + NUL */
                    path = malloc(plen);
                    if (path) snprintf(path, plen, "<%s>", name);
                }
                free(name);
                while (p->current->type != TOK_GT && p->current->type != TOK_EOF) advance(p);
                if (p->current->type == TOK_GT) advance(p);
                else {
                    parse_error(p, "expected '>' in import");
                    break;
                }
            } else if (p->current->type == TOK_STRING) {
                path = strdup(p->current->value);
                advance(p);
            } else {
                path = strdup(p->current->value);
                advance(p);
            }
            expect(p, TOK_SEMICOLON, "';'");
            decl = new_node(NODE_IMPORT, p->current->line, p->current->filename);
            decl->data.import.path = path;
        }
        else if (p->current->type == TOK_CONST) {
            advance(p);
            /* one Const keyword may introduce several constants */
            while (p->current->type == TOK_IDENT) {
                char *name = strdup(p->current->value);
                advance(p);
                expect(p, TOK_EQUALS, "'='");
                ASTNode *val = parse_expression(p);
                expect(p, TOK_SEMICOLON, "';'");
                ASTNode *cd = new_node(NODE_CONST_DECL, p->current->line, p->current->filename);
                cd->data.decl.name = name;
                cd->data.decl.value = val;
                if (!head) head = cd; else tail->next = cd;
                tail = cd;
            }
            continue;
        }
        else if (p->current->type == TOK_TYPE) {
            advance(p);
            int any = 0;
            while (p->current->type == TOK_IDENT) {
                char *name = strdup(p->current->value);
                advance(p);
                expect(p, TOK_EQUALS, "'='");
                ASTNode *type = NULL;
                if (p->current->type == TOK_CLASS) {
                    advance(p);
                    char *cls_base = parse_class_header_base(p);
                    type = parse_class_body(p, name, cls_base);
                } else {
                    type = parse_type(p);
                }
                expect(p, TOK_SEMICOLON, "';'");
                ASTNode *tdecl = new_node(NODE_TYPE_DECL, p->current->line, p->current->filename);
                tdecl->data.decl.name = name;
                tdecl->data.decl.type_expr = type;
                if (!head) head = tdecl;
                else tail->next = tdecl;
                tail = tdecl;
                any = 1;
            }
            if (!any) {
                parse_error(p, "expected type name after Type");
            }
            continue;
        }
        else if (p->current->type == TOK_VAR) {
            advance(p);
            ASTNode *vh = NULL, *vt = NULL;
            parse_var_section(p, &vh, &vt);
            if (vh) { if (!head) head = vh; else tail->next = vh; tail = vt; }
            continue;
        }
        else if (p->current->type == TOK_FUNC || p->current->type == TOK_PROC ||
                 p->current->type == TOK_CONSTRUCTOR || p->current->type == TOK_DESTRUCTOR) {
            int is_func = (p->current->type == TOK_FUNC);
            int is_ctor = (p->current->type == TOK_CONSTRUCTOR);
            int is_dtor = (p->current->type == TOK_DESTRUCTOR);
            advance(p);
            if (p->current->type != TOK_IDENT) {
                parse_error(p, "expected identifier after Func/Proc");
                continue;
            }
            char *first_name = strdup(p->current->value);
            advance(p);
            char *class_name = NULL, *func_name = NULL;
            int is_method = 0;
            if (p->current->type == TOK_DOT) {
                is_method = 1;
                class_name = first_name;
                advance(p);
                if (p->current->type != TOK_IDENT) {
                    parse_error(p, "expected method name after '.'");
                    continue;
                }
                func_name = strdup(p->current->value);
                advance(p);
            } else {
                func_name = first_name;
            }
            ASTNode *params = NULL, *param_tail = NULL;
            if (p->current->type == TOK_LPAREN) {
                advance(p);
                while (p->current->type != TOK_RPAREN) {
                    int is_ref = 0;
                    if (match(p, TOK_VAR)) is_ref = 1;
                    if (p->current->type != TOK_IDENT) {
                        parse_error(p, "expected parameter name");
                        break;
                    }
                    char *pname = strdup(p->current->value);
                    advance(p);
                    expect(p, TOK_COLON, "':'");
                    ASTNode *ptype = parse_type(p);
                    ASTNode *param = new_node(NODE_VAR_DECL, p->current->line, p->current->filename);
                    param->data.decl.name = pname;
                    param->data.decl.type_expr = ptype;
                    param->data.decl.value = (ASTNode*)(intptr_t)is_ref;
                    if (!params) params = param;
                    else param_tail->next = param;
                    param_tail = param;
                    if (p->current->type == TOK_SEMICOLON) advance(p);
                    else break;
                }
                expect(p, TOK_RPAREN, "')'");
            }
            ASTNode *ret_type = NULL;
            if (is_func) {
                expect(p, TOK_COLON, "':'");
                ret_type = parse_type(p);
            }
            match(p, TOK_SEMICOLON);
            ASTNode *locals = NULL, *local_tail = NULL;
            while (p->current->type == TOK_VAR) {
                advance(p);
                parse_var_section(p, &locals, &local_tail);
            }
            expect(p, TOK_RUN, "Run");
            ASTNode *body = parse_block(p);
            match(p, TOK_SEMICOLON);
            if (locals) {
                ASTNode *last = locals;
                while (last->next) last = last->next;
                last->next = body->data.block.stmt_list;
                body->data.block.stmt_list = locals;
            }
            decl = new_node(is_func ? NODE_FUNC_DECL : NODE_PROC_DECL, p->current->line, p->current->filename);
            if (is_ctor) {
                decl->data.func.name = strdup("Constructor");
                free(func_name);
                func_name = NULL;
            } else if (is_dtor) {
                decl->data.func.name = strdup("Destructor");
                free(func_name);
                func_name = NULL;
            } else {
                decl->data.func.name = func_name;
                func_name = NULL;
            }
            decl->data.func.params = params;
            decl->data.func.return_type = ret_type;
            decl->data.func.body = body;
            decl->data.func.is_method = is_method;
            decl->data.func.class_name = class_name;
        }
        else {
            parse_error(p, "unexpected declaration");
            advance(p);
            continue;
        }

        if (decl) {
            if (!head) head = decl;
            else tail->next = decl;
            tail = decl;
        }
    }

    /* ---------- "Enter" ---------- */
    expect(p, TOK_ENTER, "Enter");
    if (p->current->type == TOK_IDENT) {
        advance(p);  /* program name is optional metadata; discard */
    } else {
        parse_error(p, "expected identifier after Enter");
    }
    expect(p, TOK_SEMICOLON, "';'");

    /* ---------- Declarations after Enter ---------- */
    while (p->current->type != TOK_RUN && p->current->type != TOK_EOF) {
        ASTNode *decl = NULL;

        if (p->current->type == TOK_IDENT && p->current->value &&
            (strcmp(p->current->value, "Unit") == 0 || strcmp(p->current->value, "EndUnit") == 0)) {
            int is_begin = (strcmp(p->current->value, "Unit") == 0);
            advance(p);
            char *uname = NULL;
            if (is_begin) {
                if (p->current->type == TOK_IDENT) { uname = strdup(p->current->value); advance(p); }
                else parse_error(p, "expected a unit name after Unit");
            }
            expect(p, TOK_SEMICOLON, "';'");
            decl = new_node(is_begin ? NODE_UNIT_BEGIN : NODE_UNIT_END, p->current->line, p->current->filename);
            decl->data.import.path = uname;
        }
        else if (p->current->type == TOK_IMPORT) {
            advance(p);
            char *path = NULL;
            if (p->current->type == TOK_LT) {
                const char *src = p->lex->src;
                int pos = p->lex->pos;
                int start = pos;
                while (src[pos] && src[pos] != '>') pos++;
                if (src[pos] != '>') {
                    parse_error(p, "unmatched '<' in import");
                    break;
                }
                char *name = malloc(pos - start + 1);
                strncpy(name, src + start, pos - start);
                name[pos - start] = '\0';
                {
                    size_t plen = strlen(name) + 4; /* < + name + > + NUL */
                    path = malloc(plen);
                    if (path) snprintf(path, plen, "<%s>", name);
                }
                free(name);
                while (p->current->type != TOK_GT && p->current->type != TOK_EOF) advance(p);
                if (p->current->type == TOK_GT) advance(p);
                else {
                    parse_error(p, "expected '>' in import");
                    break;
                }
            } else if (p->current->type == TOK_STRING) {
                path = strdup(p->current->value);
                advance(p);
            } else {
                path = strdup(p->current->value);
                advance(p);
            }
            expect(p, TOK_SEMICOLON, "';'");
            decl = new_node(NODE_IMPORT, p->current->line, p->current->filename);
            decl->data.import.path = path;
        }
        else if (p->current->type == TOK_CONST) {
            advance(p);
            /* one Const keyword may introduce several constants */
            while (p->current->type == TOK_IDENT) {
                char *name = strdup(p->current->value);
                advance(p);
                expect(p, TOK_EQUALS, "'='");
                ASTNode *val = parse_expression(p);
                expect(p, TOK_SEMICOLON, "';'");
                ASTNode *cd = new_node(NODE_CONST_DECL, p->current->line, p->current->filename);
                cd->data.decl.name = name;
                cd->data.decl.value = val;
                if (!head) head = cd; else tail->next = cd;
                tail = cd;
            }
            continue;
        }
        else if (p->current->type == TOK_TYPE) {
            advance(p);
            int any = 0;
            while (p->current->type == TOK_IDENT) {
                char *name = strdup(p->current->value);
                advance(p);
                expect(p, TOK_EQUALS, "'='");
                ASTNode *type = NULL;
                if (p->current->type == TOK_CLASS) {
                    advance(p);
                    char *cls_base = parse_class_header_base(p);
                    type = parse_class_body(p, name, cls_base);
                } else {
                    type = parse_type(p);
                }
                expect(p, TOK_SEMICOLON, "';'");
                ASTNode *tdecl = new_node(NODE_TYPE_DECL, p->current->line, p->current->filename);
                tdecl->data.decl.name = name;
                tdecl->data.decl.type_expr = type;
                if (!head) head = tdecl;
                else tail->next = tdecl;
                tail = tdecl;
                any = 1;
            }
            if (!any) {
                parse_error(p, "expected type name after Type");
            }
            continue;
        }
        else if (p->current->type == TOK_VAR) {
            advance(p);
            ASTNode *var_head = NULL, *var_tail = NULL;
            parse_var_section(p, &var_head, &var_tail);
            if (var_head) { if (!head) head = var_head; else tail->next = var_head; tail = var_tail; }
            continue;
        }
        else if (p->current->type == TOK_FUNC || p->current->type == TOK_PROC ||
                 p->current->type == TOK_CONSTRUCTOR || p->current->type == TOK_DESTRUCTOR) {

            int is_func = (p->current->type == TOK_FUNC);
            int is_ctor = (p->current->type == TOK_CONSTRUCTOR);
            int is_dtor = (p->current->type == TOK_DESTRUCTOR);
            advance(p);
            if (p->current->type != TOK_IDENT) {
                parse_error(p, "expected identifier after Func/Proc/Constructor");
                continue;
            }
            char *first_name = strdup(p->current->value);
            advance(p);
            char *class_name = NULL, *func_name = NULL;
            int is_method = 0;
            if (p->current->type == TOK_DOT) {
                is_method = 1;
                class_name = first_name;
                advance(p);
                if (p->current->type != TOK_IDENT) {
                    parse_error(p, "expected method name after '.'");
                    continue;
                }
                func_name = strdup(p->current->value);
                advance(p);
            } else {
                func_name = first_name;
            }
            ASTNode *params = NULL, *param_tail = NULL;
            if (p->current->type == TOK_LPAREN) {
                advance(p);
                while (p->current->type != TOK_RPAREN) {
                    int is_ref = 0;
                    if (match(p, TOK_VAR)) is_ref = 1;
                    if (p->current->type != TOK_IDENT) {
                        parse_error(p, "expected parameter name");
                        break;
                    }
                    char *pname = strdup(p->current->value);
                    advance(p);
                    expect(p, TOK_COLON, "':'");
                    ASTNode *ptype = parse_type(p);
                    ASTNode *param = new_node(NODE_VAR_DECL, p->current->line, p->current->filename);
                    param->data.decl.name = pname;
                    param->data.decl.type_expr = ptype;
                    param->data.decl.value = (ASTNode*)(intptr_t)is_ref;
                    if (!params) params = param;
                    else param_tail->next = param;
                    param_tail = param;
                    if (p->current->type == TOK_SEMICOLON) advance(p);
                    else break;
                }
                expect(p, TOK_RPAREN, "')'");
            }
            ASTNode *ret_type = NULL;
            if (is_func) {
                expect(p, TOK_COLON, "':'");
                ret_type = parse_type(p);
            }
            match(p, TOK_SEMICOLON);
            ASTNode *locals = NULL, *local_tail = NULL;
            while (p->current->type == TOK_VAR) {
                advance(p);
                parse_var_section(p, &locals, &local_tail);
            }
            expect(p, TOK_RUN, "Run");
            ASTNode *body = parse_block(p);
            match(p, TOK_SEMICOLON);
            if (locals) {
                ASTNode *last = locals;
                while (last->next) last = last->next;
                last->next = body->data.block.stmt_list;
                body->data.block.stmt_list = locals;
            }
            decl = new_node(is_func ? NODE_FUNC_DECL : NODE_PROC_DECL, p->current->line, p->current->filename);
            if (is_ctor) {
                decl->data.func.name = strdup("Constructor");
                free(func_name);
                func_name = NULL;
            } else if (is_dtor) {
                decl->data.func.name = strdup("Destructor");
                free(func_name);
                func_name = NULL;
            } else {
                decl->data.func.name = func_name;
                func_name = NULL;
            }
            decl->data.func.params = params;
            decl->data.func.return_type = ret_type;
            decl->data.func.body = body;
            decl->data.func.is_method = is_method;
            decl->data.func.class_name = class_name;
        }
        else {
            break;
        }

        if (decl) {
            if (!head) head = decl;
            else tail->next = decl;
            tail = decl;
        }
    }

    /* ---------- Main Run block ---------- */
    expect(p, TOK_RUN, "Run");
    ASTNode *main_body = parse_block(p);

    expect(p, TOK_EXIT, "Exit");
    expect(p, TOK_DOT, "'.'");

    ASTNode *main_node = new_node(NODE_MAIN_BODY, p->current->line, p->current->filename);
    main_node->data.block.stmt_list = main_body->data.block.stmt_list;
    if (!head) head = main_node;
    else tail->next = main_node;
    tail = main_node;

    ASTNode *prog = new_node(NODE_PROGRAM, p->current->line, p->current->filename);
    prog->data.block.stmt_list = head;
    return prog;
}

/* ================== Emitter ================== */

static FILE *out;
static int indent_level = 0;
static int in_function = 0;
static char *current_function_name = NULL;

static int emitting_lvalue = 0;
static char *current_class_name = NULL;

/* ---- program-wide symbol tables filled by collect_info() ---- */
typedef struct { char *name; char *base; ASTNode *node; } ClassInfo;
static ClassInfo g_classes[256];  static int g_nclasses = 0;
static char *g_methods[2048];     static int g_nmethods = 0;
static char *g_fields[2048];      static int g_nfields = 0;
static char *g_props[512];        static int g_nprops = 0;
static char *g_units[64];         static int g_nunits = 0;
static char *g_unit_funcs[2048];  static int g_nunit_funcs = 0;
static ASTNode *g_types[1024];  static int g_ntypes = 0;
static ASTNode *g_gvars[2048];  static int g_ngvars = 0;

static int name_in(char **list, int n, const char *s) {
    for (int i = 0; i < n; i++) if (strcmp(list[i], s) == 0) return 1;
    return 0;
}
static void name_add(char **list, int *n, int cap, const char *s) {
    if (!s || name_in(list, *n, s) || *n >= cap) return;
    list[(*n)++] = strdup(s);
}
static ClassInfo *find_class(const char *name) {
    if (!name) return NULL;
    for (int i = 0; i < g_nclasses; i++) if (strcmp(g_classes[i].name, name) == 0) return &g_classes[i];
    return NULL;
}
static int class_polymorphic_depth(ClassInfo *ci, int depth) {
    if (!ci || depth > 32) return 0;
    for (ASTNode *m = ci->node->data.class.methods; m; m = m->next)
        if (m->data.func.is_virtual || m->data.func.is_override || m->data.func.is_abstract) return 1;
    return class_polymorphic_depth(find_class(ci->base), depth + 1);
}
static int class_polymorphic(ClassInfo *ci) { return class_polymorphic_depth(ci, 0); }

static int class_has_property(const char *cname, const char *prop) {
    int depth = 0;
    ClassInfo *ci = find_class(cname);
    while (ci && depth++ < 32) {
        for (ASTNode *f = ci->node->data.class.fields; f; f = f->next)
            if (f->type == NODE_PROPERTY && strcmp(f->data.property.name, prop) == 0) return 1;
        ci = find_class(ci->base);
    }
    return 0;
}
static int class_declares_method(ASTNode *cls, const char *name) {
    for (ASTNode *m = cls->data.class.methods; m; m = m->next)
        if (m->data.func.name && strcmp(m->data.func.name, name) == 0) return 1;
    return 0;
}

static int class_chain_has_method(ClassInfo *ci, const char *name) {
    int d = 0;
    while (ci && d++ < 32) {
        if (class_declares_method(ci->node, name)) return 1;
        ci = find_class(ci->base);
    }
    return 0;
}

static void collect_info(ASTNode *list) {
    const char *cur_unit = NULL;
    for (ASTNode *n = list; n; n = n->next) {
        if (n->type == NODE_UNIT_BEGIN) {
            cur_unit = n->data.import.path;
            name_add(g_units, &g_nunits, 64, cur_unit);
        } else if (n->type == NODE_UNIT_END) {
            cur_unit = NULL;
        } else if ((n->type == NODE_FUNC_DECL || n->type == NODE_PROC_DECL) && cur_unit && !n->data.func.is_method) {
            name_add(g_unit_funcs, &g_nunit_funcs, 2048, n->data.func.name);
        } else if (n->type == NODE_VAR_DECL) {
            if (g_ngvars < 2048) g_gvars[g_ngvars++] = n;
        } else if (n->type == NODE_TYPE_DECL && n->data.decl.type_expr) {
            if (g_ntypes < 1024) g_types[g_ntypes++] = n;
            ASTNode *te = n->data.decl.type_expr;
            if (te->type == NODE_CLASS_DECL && g_nclasses < 256) {
                g_classes[g_nclasses].name = te->data.class.name;
                g_classes[g_nclasses].base = te->data.class.base;
                g_classes[g_nclasses].node = te;
                g_nclasses++;
                for (ASTNode *f = te->data.class.fields; f; f = f->next) {
                    if (f->type == NODE_PROPERTY) name_add(g_props, &g_nprops, 512, f->data.property.name);
                    else if (f->type == NODE_VAR_DECL) name_add(g_fields, &g_nfields, 2048, f->data.decl.name);
                }
                for (ASTNode *m = te->data.class.methods; m; m = m->next)
                    if (m->data.func.name && strcmp(m->data.func.name, "Constructor") != 0 &&
                        strcmp(m->data.func.name, "Destructor") != 0)
                        name_add(g_methods, &g_nmethods, 2048, m->data.func.name);
            } else if (te->type == NODE_RECORD_DECL) {
                for (ASTNode *f = te->data.record.fields; f; f = f->next)
                    name_add(g_fields, &g_nfields, 2048, f->data.decl.name);
            }
        }
    }
}

static void emit_indent() {
    for (int i = 0; i < indent_level; i++) fputc(' ', out);
}

static void emit_line(const char *s) {
    emit_indent();
    fprintf(out, "%s\n", s);
}

static void emit_begin_block() {
    emit_line("{");
    indent_level += 2;
}

static void emit_end_block() {
    indent_level -= 2;
    emit_line("}");
}

static void emit_expr(ASTNode *node);
/* element count of an Array[low..high]; indexes low..high stay valid when low > 0 */
static void emit_array_size(ASTNode *te) {
    ASTNode *lo = te->data.array_type.low, *hi = te->data.array_type.high;
    fprintf(out, "(");
    if (hi) emit_expr(hi); else fprintf(out, "0");
    if (lo && lo->type == NODE_NUMBER && atoi(lo->data.number.value) > 0) {
        fprintf(out, ")+1");
    } else {
        fprintf(out, ")-(");
        if (lo) emit_expr(lo); else fprintf(out, "0");
        fprintf(out, ")+1");
    }
}
/* "type name" including array declarators:  int a[(9)-(0)+1] */
static void emit_type(ASTNode *node);
static void emit_typed_name(ASTNode *te, const char *name) {
    if (te && te->type == NODE_ARRAY_TYPE) {
        emit_type(te->data.array_type.base);
        fprintf(out, " %s[", name);
        emit_array_size(te);
        fprintf(out, "]");
    } else {
        emit_type(te);
        fprintf(out, " %s", name);
    }
}
static void emit_type(ASTNode *node) {
    if (!node) return;
    switch (node->type) {
        case NODE_SIMPLE_TYPE: {
            char *n = node->data.simple_type.name;
            if (strcmp(n, "Integer") == 0) fprintf(out, "int");
            else if (strcmp(n, "Real") == 0) fprintf(out, "double");
            else if (strcmp(n, "Boolean") == 0) fprintf(out, "bool");
            else if (strcmp(n, "String") == 0) fprintf(out, "std::string");
            else if (strcmp(n, "Char") == 0) fprintf(out, "char");
            else if (strcmp(n, "Byte") == 0) fprintf(out, "unsigned char");
            else if (strcmp(n, "HINST") == 0) fprintf(out, "HINSTANCE");
            else if (strcmp(n, "PChar") == 0) fprintf(out, "const char*");
            else fprintf(out, "%s", n);
            break;
        }
        case NODE_ARRAY_TYPE: {
            emit_type(node->data.array_type.base);
            fprintf(out, "[");
            emit_array_size(node);
            fprintf(out, "]");
            break;
        }
        case NODE_POINTER_TYPE: {
            emit_type(node->data.pointer_type.base);
            fprintf(out, "*");
            break;
        }
        case NODE_PROC_TYPE:
        case NODE_FUNC_TYPE: {
            if (node->type == NODE_FUNC_TYPE && node->data.proc_type.return_type)
                emit_type(node->data.proc_type.return_type);
            else
                fprintf(out, "void");
            fprintf(out, " (*)(");
            ASTNode *p = node->data.proc_type.params;
            int first = 1;
            while (p) {
                if (!first) fprintf(out, ", ");
                int is_ref = (int)(intptr_t)p->data.decl.value;
                emit_type(p->data.decl.type_expr);
                if (is_ref) fprintf(out, "&");
                fprintf(out, " %s", p->data.decl.name);
                first = 0;
                p = p->next;
            }
            if (first) fprintf(out, "void");
            fprintf(out, ")");
            break;
        }
        case NODE_RECORD_DECL: {
            fprintf(out, "struct {\n");
            indent_level += 2;
            ASTNode *f = node->data.record.fields;
            while (f) {
                emit_indent();
                emit_typed_name(f->data.decl.type_expr, f->data.decl.name);
                fprintf(out, ";\n");
                f = f->next;
            }
            indent_level -= 2;
            emit_indent();
            fprintf(out, "}");
            break;
        }
        default:
            fprintf(out, "/* unknown type */");
            break;
    }
}

static int is_bool_expr(ASTNode *n) {
    if (!n) return 0;
    if (n->type == NODE_NUMBER)
        return n->data.number.value && (strcmp(n->data.number.value, "true") == 0 || strcmp(n->data.number.value, "false") == 0);
    if (n->type == NODE_UNOP) return n->data.unop.op == TOK_NOT;
    if (n->type == NODE_BINOP) {
        switch (n->data.binop.op) {
            case TOK_EQ: case TOK_EQUALS: case TOK_NEQ: case TOK_LT: case TOK_GT: case TOK_LE: case TOK_GE:
                return 1;
            case TOK_AND: case TOK_OR:
                return is_bool_expr(n->data.binop.left) || is_bool_expr(n->data.binop.right);
            default: return 0;
        }
    }
    return 0;
}

/* ---- With support: which names belong to the object/record named in "With expr Do" ---- */
typedef struct { ClassInfo *ci; ASTNode *rec; } WithTarget;
static ASTNode *g_scope_params = NULL, *g_scope_body = NULL;
static struct { char *var; WithTarget t; } g_with[16];
static int g_nwith = 0, g_with_seq = 0;

static ASTNode *find_type_decl(const char *name) {
    for (int i = 0; i < g_ntypes; i++) if (strcmp(g_types[i]->data.decl.name, name) == 0) return g_types[i];
    return NULL;
}
static WithTarget target_from_type(ASTNode *te) {
    WithTarget w = {NULL, NULL};
    for (int guard = 0; te && guard < 16; guard++) {
        if (te->type == NODE_POINTER_TYPE) { te = te->data.pointer_type.base; continue; }
        if (te->type == NODE_RECORD_DECL) { w.rec = te; return w; }
        if (te->type == NODE_CLASS_DECL) { w.ci = find_class(te->data.class.name); return w; }
        if (te->type == NODE_SIMPLE_TYPE) {
            ClassInfo *ci = find_class(te->data.simple_type.name);
            if (ci) { w.ci = ci; return w; }
            ASTNode *td = find_type_decl(te->data.simple_type.name);
            if (!td) return w;
            te = td->data.decl.type_expr;
            continue;
        }
        break;
    }
    return w;
}
static ASTNode *lookup_var_type(const char *name) {
    for (ASTNode *pp = g_scope_params; pp; pp = pp->next)
        if (strcmp(pp->data.decl.name, name) == 0) return pp->data.decl.type_expr;
    for (ASTNode *v = g_scope_body; v && v->type == NODE_VAR_DECL; v = v->next)
        if (strcmp(v->data.decl.name, name) == 0) return v->data.decl.type_expr;
    for (int i = 0; i < g_ngvars; i++)
        if (strcmp(g_gvars[i]->data.decl.name, name) == 0) return g_gvars[i]->data.decl.type_expr;
    return NULL;
}
static ASTNode *member_type(WithTarget w, const char *field) {
    int depth = 0;
    ClassInfo *ci = w.ci;
    if (w.rec) {
        for (ASTNode *f = w.rec->data.record.fields; f; f = f->next)
            if (strcmp(f->data.decl.name, field) == 0) return f->data.decl.type_expr;
        return NULL;
    }
    while (ci && depth++ < 32) {
        for (ASTNode *f = ci->node->data.class.fields; f; f = f->next) {
            if (f->type == NODE_VAR_DECL && strcmp(f->data.decl.name, field) == 0) return f->data.decl.type_expr;
            if (f->type == NODE_PROPERTY && strcmp(f->data.property.name, field) == 0) return f->data.property.type_expr;
        }
        ci = find_class(ci->base);
    }
    return NULL;
}
static ASTNode *expr_type(ASTNode *e) {
    if (!e) return NULL;
    switch (e->type) {
        case NODE_VAR: return lookup_var_type(e->data.var.name);
        case NODE_POINTER_DEREF: {
            ASTNode *t = expr_type(e->data.pointer_deref.ptr_expr);
            return (t && t->type == NODE_POINTER_TYPE) ? t->data.pointer_type.base : t;
        }
        case NODE_ARRAY_INDEX: {
            ASTNode *t = expr_type(e->data.array_index.array_expr);
            return (t && t->type == NODE_ARRAY_TYPE) ? t->data.array_type.base : NULL;
        }
        case NODE_RECORD_FIELD: {
            ASTNode *t = expr_type(e->data.record_field.record_expr);
            WithTarget w = target_from_type(t);
            return member_type(w, e->data.record_field.field);
        }
        default: return NULL;
    }
}
static int with_has_member(WithTarget w, const char *name) {
    if (w.rec) return member_type(w, name) != NULL;
    int depth = 0;
    ClassInfo *ci = w.ci;
    while (ci && depth++ < 32) {
        for (ASTNode *f = ci->node->data.class.fields; f; f = f->next) {
            if (f->type == NODE_VAR_DECL && strcmp(f->data.decl.name, name) == 0) return 1;
            if (f->type == NODE_PROPERTY && strcmp(f->data.property.name, name) == 0) return 1;
        }
        for (ASTNode *m = ci->node->data.class.methods; m; m = m->next)
            if (m->data.func.name && strcmp(m->data.func.name, name) == 0) return 1;
        ci = find_class(ci->base);
    }
    return 0;
}

static void emit_expr(ASTNode *node) {
    if (!node) return;
    switch (node->type) {
        case NODE_NUMBER: fprintf(out, "%s", node->data.number.value); break;
        case NODE_REAL: fprintf(out, "%s", node->data.number.value); break;
        case NODE_STRING: fprintf(out, "\"%s\"", node->data.string.value); break;
        case NODE_VAR: {
            const char *nm = node->data.var.name;
            if (strcmp(nm, "Self") == 0) { fprintf(out, "this"); break; }
            for (int wi = g_nwith - 1; wi >= 0; wi--) {
                if ((g_with[wi].t.ci || g_with[wi].t.rec) && with_has_member(g_with[wi].t, nm)) {
                    fprintf(out, "%s.%s", g_with[wi].var, nm);
                    if (!emitting_lvalue && g_with[wi].t.ci && name_in(g_props, g_nprops, nm) &&
                        !name_in(g_fields, g_nfields, nm))
                        fprintf(out, ".get()");
                    goto var_done;
                }
            }
            fprintf(out, "%s", nm);
            if (current_class_name && !emitting_lvalue && class_has_property(current_class_name, nm))
                fprintf(out, ".get()");
            var_done:
            break;
        }
        case NODE_BINOP: {
            if (node->data.binop.op == TOK_SLASH) {          /* "/" is always real division (use Div for integers) */
                fprintf(out, "((double)(");
                emit_expr(node->data.binop.left);
                fprintf(out, ") / (");
                emit_expr(node->data.binop.right);
                fprintf(out, "))");
                break;
            }
            if ((node->data.binop.op == TOK_AND || node->data.binop.op == TOK_OR) &&
                (is_bool_expr(node->data.binop.left) || is_bool_expr(node->data.binop.right))) {
                fputc('(', out);
                emit_expr(node->data.binop.left);
                fprintf(out, node->data.binop.op == TOK_AND ? " && " : " || ");
                emit_expr(node->data.binop.right);
                fputc(')', out);
                break;
            }
            fputc('(', out);
            emit_expr(node->data.binop.left);
            int op = node->data.binop.op;
            switch (op) {
                case TOK_PLUS: fputc('+', out); break;
                case TOK_MINUS: fputc('-', out); break;
                case TOK_STAR: fputc('*', out); break;
                case TOK_SLASH: fputc('/', out); break;
                case TOK_DIV: fputc('/', out); break;
                case TOK_MOD: fputc('%', out); break;
                case TOK_SHL: fprintf(out, "<<"); break;
                case TOK_SHR: fprintf(out, ">>"); break;
                case TOK_AND: fputc('&', out); break;
                case TOK_OR: fputc('|', out); break;
                case TOK_XOR: fputc('^', out); break;
                case TOK_EQ: fprintf(out, "=="); break;
                case TOK_EQUALS: fprintf(out, "=="); break;
                case TOK_NEQ: fprintf(out, "!="); break;
                case TOK_LT: fputc('<', out); break;
                case TOK_GT: fputc('>', out); break;
                case TOK_LE: fprintf(out, "<="); break;
                case TOK_GE: fprintf(out, ">="); break;
                default: fprintf(out, "/* op */");
            }
            emit_expr(node->data.binop.right);
            fputc(')', out);
            break;
        }
        case NODE_UNOP: {
            int op = node->data.unop.op;
            if (op == TOK_AT) { fprintf(out, "&"); emit_expr(node->data.unop.operand); }
            else if (op == TOK_CARET) { fprintf(out, "(*"); emit_expr(node->data.unop.operand); fprintf(out, ")"); }
            else if (op == TOK_MINUS) { fputc('-', out); emit_expr(node->data.unop.operand); }
            else if (op == TOK_NOT) { fprintf(out, "!"); emit_expr(node->data.unop.operand); }
            else fprintf(out, "/* unop */");
            break;
        }
        case NODE_ARRAY_INDEX: {
            emit_expr(node->data.array_index.array_expr);
            fputc('[', out);
            emit_expr(node->data.array_index.index_expr);
            fputc(']', out);
            break;
        }
        case NODE_RECORD_FIELD: {
            ASTNode *re = node->data.record_field.record_expr;
            const char *fld = node->data.record_field.field;
            if (re && re->type == NODE_VAR && name_in(g_units, g_nunits, re->data.var.name)) {
                fprintf(out, "%s::%s", re->data.var.name, fld);
                if (!emitting_lvalue && name_in(g_unit_funcs, g_nunit_funcs, fld)) fprintf(out, "()");
                break;
            }
            emit_expr(re);
            fprintf(out, ".%s", fld);
            if (!emitting_lvalue && fld) {
                int isM = name_in(g_methods, g_nmethods, fld);
                int isF = name_in(g_fields, g_nfields, fld);
                int isP = name_in(g_props, g_nprops, fld);
                int up = isupper((unsigned char)fld[0]);
                if (isP && !isF && !isM) fprintf(out, ".get()");
                else if (isM && !isF) fprintf(out, "()");
                else if (isM && isF) { if (up) fprintf(out, "()"); }
                else if (!isF && !isP && up) fprintf(out, "()");     /* unknown member: legacy rule */
            }
            break;
        }
        case NODE_POINTER_DEREF: {
            fprintf(out, "(*");
            emit_expr(node->data.pointer_deref.ptr_expr);
            fprintf(out, ")");
            break;
        }
        case NODE_CALL: {
            int saved = emitting_lvalue;
            emitting_lvalue = 1;
            emit_expr(node->data.call.func);
            emitting_lvalue = saved;
            fputc('(', out);
            ASTNode *arg = node->data.call.args;
            while (arg) {
                emit_expr(arg);
                arg = arg->next;
                if (arg) fprintf(out, ", ");
            }
            fputc(')', out);
            break;
        }
        case NODE_NEW: {
            fprintf(out, "new %s(", node->data.new_stmt.class_name);
            ASTNode *arg = node->data.new_stmt.args;
            while (arg) {
                emit_expr(arg);
                arg = arg->next;
                if (arg) fprintf(out, ", ");
            }
            fputc(')', out);
            break;
        }
        case NODE_SIZEOF: {
            fprintf(out, "sizeof(");
            if (node->data.size_offset.type_expr)
                emit_type(node->data.size_offset.type_expr);
            else if (node->data.size_offset.type_name)
                fprintf(out, "%s", node->data.size_offset.type_name);
            else
                fprintf(out, "/* type */");
            fprintf(out, ")");
            break;
        }
        default:
            fprintf(out, "/* expr */");
            break;
    }
}


static void emit_absolute_decl(ASTNode *node) {
    ASTNode *te = node->data.decl.type_expr;
    ASTNode *v = node->data.decl.value;
    int scalar = te && (te->type == NODE_POINTER_TYPE ||
                        (te->type == NODE_SIMPLE_TYPE && strcmp(te->data.simple_type.name, "String") != 0));
    if (v && v->type == NODE_NUMBER) {
        if (scalar) fprintf(out, "volatile ");
        emit_type(te);
        fprintf(out, "& %s = *(", node->data.decl.name);
        if (scalar) fprintf(out, "volatile ");
        emit_type(te);
        fprintf(out, "*)(uintptr_t)(");
        emit_expr(v);
        fprintf(out, ");\n");
    } else {
        emit_type(te);
        fprintf(out, "& %s = (", node->data.decl.name);
        emit_type(te);
        fprintf(out, "&)(");
        emit_expr(v);
        fprintf(out, ");\n");
    }
}

static void emit_stmt(ASTNode *node) {
    if (!node) return;
    switch (node->type) {
        case NODE_BLOCK: {
            emit_begin_block();
            ASTNode *s = node->data.block.stmt_list;
            while (s) { emit_stmt(s); s = s->next; }
            emit_end_block();
            break;
        }
        case NODE_MAIN_BODY: {
            ASTNode *s = node->data.block.stmt_list;
            while (s) { emit_stmt(s); s = s->next; }
            break;
        }
        case NODE_ASSIGN: {
            emit_indent();
            {
                if (in_function && current_function_name &&
                    node->data.assign.lvalue->type == NODE_VAR &&
                    strcmp(node->data.assign.lvalue->data.var.name, current_function_name) == 0) {
                    fprintf(out, "_result = ");
                    emit_expr(node->data.assign.expr);
                    fprintf(out, ";\n");
                } else {
                    int saved = emitting_lvalue;
                    emitting_lvalue = 1;
                    emit_expr(node->data.assign.lvalue);
                    emitting_lvalue = saved;
                    fprintf(out, " = ");
                    emit_expr(node->data.assign.expr);
                    fprintf(out, ";\n");
                }
            }
            break;
        }
        case NODE_PRINT: {
            emit_indent();
            fprintf(out, "std::cout");
            ASTNode *arg = node->data.print.expr;
            while (arg) {
                fprintf(out, " << ");
                emit_expr(arg);
                arg = arg->next;
            }
            fprintf(out, " << std::endl;\n");
            break;
        }
        case NODE_INPUT: {
            emit_indent();
            fprintf(out, "_vtx_input(");
            {
                int sv = emitting_lvalue;
                emitting_lvalue = 1;
                emit_expr(node->data.input_var.var);
                emitting_lvalue = sv;
            }
            fprintf(out, ");\n");
            break;
        }
        case NODE_IF: {
            emit_indent();
            fprintf(out, "if (");
            emit_expr(node->data.if_stmt.cond);
            fprintf(out, ") {\n");
            indent_level += 2;
            if (node->data.if_stmt.then_stmt) {
                if (node->data.if_stmt.then_stmt->type == NODE_BLOCK) {
                    ASTNode *s = node->data.if_stmt.then_stmt->data.block.stmt_list;
                    while (s) { emit_stmt(s); s = s->next; }
                } else {
                    emit_stmt(node->data.if_stmt.then_stmt);
                }
            }
            indent_level -= 2;
            emit_indent();
            fprintf(out, "}");
            if (node->data.if_stmt.else_stmt) {
                fprintf(out, " else {\n");
                indent_level += 2;
                if (node->data.if_stmt.else_stmt->type == NODE_BLOCK) {
                    ASTNode *s = node->data.if_stmt.else_stmt->data.block.stmt_list;
                    while (s) { emit_stmt(s); s = s->next; }
                } else if (node->data.if_stmt.else_stmt->type == NODE_IF) {
                    emit_stmt(node->data.if_stmt.else_stmt);
                } else {
                    emit_stmt(node->data.if_stmt.else_stmt);
                }
                indent_level -= 2;
                emit_indent();
                fprintf(out, "}");
            }
            fprintf(out, "\n");
            break;
        }
        case NODE_FOR: {
            emit_indent();
            fprintf(out, "for (%s = ", node->data.for_stmt.var);
            emit_expr(node->data.for_stmt.start);
            fprintf(out, "; ");
            if (node->data.for_stmt.downto) {
                fprintf(out, "%s >= ", node->data.for_stmt.var);
                emit_expr(node->data.for_stmt.end);
                fprintf(out, "; %s--", node->data.for_stmt.var);
            } else {
                fprintf(out, "%s <= ", node->data.for_stmt.var);
                emit_expr(node->data.for_stmt.end);
                fprintf(out, "; %s++", node->data.for_stmt.var);
            }
            fprintf(out, ") ");
            if (node->data.for_stmt.body->type != NODE_BLOCK) {
                fprintf(out, "\n");
                emit_stmt(node->data.for_stmt.body);
            } else {
                emit_stmt(node->data.for_stmt.body);
            }
            break;
        }
        case NODE_WHILE: {
            emit_indent();
            fprintf(out, "while (");
            emit_expr(node->data.while_stmt.cond);
            fprintf(out, ") ");
            if (node->data.while_stmt.body->type != NODE_BLOCK) {
                fprintf(out, "\n");
                emit_stmt(node->data.while_stmt.body);
            } else {
                emit_stmt(node->data.while_stmt.body);
            }
            break;
        }
        case NODE_REPEAT: {
            emit_line("do");
            emit_begin_block();
            ASTNode *s = node->data.repeat_stmt.body;
            while (s) { emit_stmt(s); s = s->next; }
            emit_end_block();
            emit_indent();
            fprintf(out, "while (!(");
            emit_expr(node->data.repeat_stmt.cond);
            fprintf(out, "));\n");
            break;
        }
        case NODE_WITH: {
            char wname[24];
            snprintf(wname, sizeof(wname), "_w%d", ++g_with_seq);
            emit_line("{");
            indent_level += 2;
            emit_indent();
            fprintf(out, "auto& %s = ", wname);
            emit_expr(node->data.with_stmt.expr);
            fprintf(out, ";\n");
            WithTarget wt = target_from_type(expr_type(node->data.with_stmt.expr));
            if (g_nwith < 16) {
                g_with[g_nwith].var = strdup(wname);
                g_with[g_nwith].t = wt;
                g_nwith++;
                emit_stmt(node->data.with_stmt.body);
                g_nwith--;
                free(g_with[g_nwith].var);
            } else {
                emit_stmt(node->data.with_stmt.body);
            }
            indent_level -= 2;
            emit_line("}");
            break;
        }
        case NODE_ATTEMPT: {
            emit_line("try");
            emit_begin_block();
            ASTNode *s = node->data.attempt.body;
            while (s) { emit_stmt(s); s = s->next; }
            emit_end_block();
            if (node->data.attempt.recover) {
                emit_line("catch (const std::exception& e)");
                emit_begin_block();
                if (node->data.attempt.err_var) {
                    emit_indent();
                    fprintf(out, "std::string %s = e.what();\n", node->data.attempt.err_var);
                }
                emit_stmt(node->data.attempt.recover);
                emit_end_block();
            } else {
                emit_line("catch (...) { throw; }");
            }
            break;
        }
        case NODE_INHERITED: {
            if (node->data.new_stmt.var) break;            /* already moved into the constructor initialiser list */
            ClassInfo *ci = current_class_name ? find_class(current_class_name) : NULL;
            const char *mname = node->data.new_stmt.class_name ? node->data.new_stmt.class_name : current_function_name;
            emit_indent();
            if (!ci || !ci->base || !mname) { fprintf(out, "/* Inherited: this class has no base class */\n"); break; }
            if (strcmp(mname, "Destructor") == 0 || strcmp(mname, "Destroy") == 0) {
                fprintf(out, "/* Inherited Destroy: the base destructor runs automatically */\n"); break;
            }
            if (strcmp(mname, "Constructor") == 0 || strcmp(mname, "Create") == 0) {
                fprintf(out, "/* Inherited Create must be the FIRST statement of a constructor */\n"); break;
            }
            fprintf(out, "_VtxBase::%s(", mname);
            for (ASTNode *a = node->data.new_stmt.args; a; a = a->next) { emit_expr(a); if (a->next) fprintf(out, ", "); }
            fprintf(out, ");\n");
            break;
        }
        case NODE_BREAK: emit_line("break;"); break;
        case NODE_CONTINUE: emit_line("continue;"); break;
        case NODE_DISPOSE: {
            emit_indent();
            fprintf(out, "delete ");
            emit_expr(node->data.dispose.ptr);
            fprintf(out, ";\n");
            break;
        }
        case NODE_ASM: {
            emit_indent();
            fprintf(out, "%s\n", node->data.asm.code);
            break;
        }
        case NODE_VAR_DECL: {
            emit_indent();
            if (node->data.decl.flags == 1 && node->data.decl.value) { emit_absolute_decl(node); break; }
            {
                ASTNode *te = node->data.decl.type_expr;
                if (te && te->type == NODE_ARRAY_TYPE) {
                    emit_typed_name(te, node->data.decl.name);
                    fprintf(out, ";\n");
                } else if (te && te->type == NODE_POINTER_TYPE) {
                    emit_type(te);
                    fprintf(out, " %s", node->data.decl.name);
                    if (node->data.decl.flags == 2 && node->data.decl.value) { fprintf(out, " = "); emit_expr(node->data.decl.value); }
                    fprintf(out, ";\n");
                } else if (te && (te->type == NODE_PROC_TYPE || te->type == NODE_FUNC_TYPE)) {
                    if (te->type == NODE_FUNC_TYPE && te->data.proc_type.return_type)
                        emit_type(te->data.proc_type.return_type);
                    else
                        fprintf(out, "void");
                    fprintf(out, " (*%s)(", node->data.decl.name);
                    ASTNode *pp = te->data.proc_type.params;
                    int first = 1;
                    while (pp) {
                        if (!first) fprintf(out, ", ");
                        emit_type(pp->data.decl.type_expr);
                        fprintf(out, " %s", pp->data.decl.name);
                        first = 0;
                        pp = pp->next;
                    }
                    if (first) fprintf(out, "void");
                    fprintf(out, ");\n");
                } else {
                    emit_type(te);
                    fprintf(out, " %s", node->data.decl.name);
                    if (node->data.decl.flags == 2 && node->data.decl.value) { fprintf(out, " = "); emit_expr(node->data.decl.value); }
                    fprintf(out, ";\n");
                }
            }
            break;
        }
        case NODE_EXPR_STMT: {
            emit_indent();
            emit_expr(node->data.expr_stmt.expr);
            fprintf(out, ";\n");
            break;
        }
        case NODE_EMPTY: break;
        default:
            emit_indent();
            fprintf(out, "/* unknown stmt */\n");
            break;
    }
}


static void emit_param_list_decl(ASTNode *params) {
    ASTNode *pp = params;
    int first = 1;
    while (pp) {
        if (!first) fprintf(out, ", ");
        int is_ref = (int)(intptr_t)pp->data.decl.value;
        ASTNode *te2 = pp->data.decl.type_expr;
        if (te2 && te2->type == NODE_ARRAY_TYPE) {
            emit_type(te2->data.array_type.base);
            if (is_ref) fprintf(out, "*& %s", pp->data.decl.name);
            else fprintf(out, " %s[]", pp->data.decl.name);
        } else if (is_ref) {
            emit_type(te2);
            fprintf(out, "& %s", pp->data.decl.name);
        } else {
            emit_type(te2);
            fprintf(out, " %s", pp->data.decl.name);
        }
        first = 0;
        pp = pp->next;
    }
}

static int cls_vis_cur = -1;
static void cls_set_vis(int v) {
    if (v == cls_vis_cur) return;
    cls_vis_cur = v;
    int sv = indent_level;
    indent_level -= 2;
    emit_indent();
    indent_level = sv;
    fprintf(out, "%s:\n", v == 1 ? "private" : (v == 2 ? "protected" : "public"));
}

static void emit_decl(ASTNode *node);

static void emit_class(ASTNode *te) {
    const char *cname = te->data.class.name;
    ClassInfo *ci = find_class(cname);
    int poly = ci ? class_polymorphic(ci) : 0;
    int has_dtor = 0;
    fprintf(out, "class %s", cname);
    if (te->data.class.base) fprintf(out, " : public %s", te->data.class.base);
    fprintf(out, " {\n");
    indent_level += 2;
    cls_vis_cur = -1;
    if (te->data.class.base) {
        int own_ctor = 0;
        for (ASTNode *m = te->data.class.methods; m; m = m->next)
            if (m->data.func.name && strcmp(m->data.func.name, "Constructor") == 0) own_ctor = 1;
        cls_set_vis(0);
        emit_indent();
        fprintf(out, "typedef %s _VtxBase;\n", te->data.class.base);
        if (!own_ctor) {           /* no constructor of its own: inherit the base class constructors */
            emit_indent();
            fprintf(out, "using %s::%s;\n", te->data.class.base, te->data.class.base);
        }
    }
    for (ASTNode *f = te->data.class.fields; f; f = f->next) {
        if (f->type != NODE_VAR_DECL) continue;
        cls_set_vis(f->data.decl.vis);
        emit_indent();
        emit_decl(f);
    }
    for (ASTNode *m = te->data.class.methods; m; m = m->next) {
        if (m->type != NODE_FUNC_DECL && m->type != NODE_PROC_DECL) continue;
        int is_ctor = (strcmp(m->data.func.name, "Constructor") == 0);
        int is_dtor = (strcmp(m->data.func.name, "Destructor") == 0);
        cls_set_vis(m->data.func.vis);
        emit_indent();
        if (is_ctor) {
            fprintf(out, "%s(", cname);
        } else if (is_dtor) {
            has_dtor = 1;
            fprintf(out, "%s~%s(", poly ? "virtual " : "", cname);
        } else {
            if (m->data.func.is_virtual || m->data.func.is_abstract) fprintf(out, "virtual ");
            if (m->data.func.return_type) emit_type(m->data.func.return_type);
            else fprintf(out, "void");
            fprintf(out, " %s(", m->data.func.name);
        }
        emit_param_list_decl(m->data.func.params);
        fprintf(out, ")");
        if (!is_ctor && !is_dtor) {
            if (m->data.func.is_override) fprintf(out, " override");
            if (m->data.func.is_abstract) fprintf(out, " = 0");
        }
        fprintf(out, ";\n");
    }
    if (poly && !has_dtor) {
        cls_set_vis(0);
        emit_indent();
        fprintf(out, "virtual ~%s() {}\n", cname);
    }
    /* properties: small proxy objects that route reads/writes to a field or a method */
    for (ASTNode *f = te->data.class.fields; f; f = f->next) {
        if (f->type != NODE_PROPERTY) continue;
        const char *pn = f->data.property.name;
        const char *rd = f->data.property.read;
        const char *wr = f->data.property.write;
        cls_set_vis(f->data.property.vis);
        emit_indent();
        fprintf(out, "struct _VtxProp_%s {\n", pn);
        indent_level += 2;
        emit_indent();
        fprintf(out, "%s* _o() const { return (%s*)((char*)this - __builtin_offsetof(%s, %s)); }\n", cname, cname, cname, pn);
        if (rd) {
            emit_indent();
            emit_type(f->data.property.type_expr);
            fprintf(out, " get() const { return _o()->%s%s; }\n", rd, class_chain_has_method(ci, rd) ? "()" : "");
            emit_indent();
            fprintf(out, "operator ");
            emit_type(f->data.property.type_expr);
            fprintf(out, "() const { return get(); }\n");
        }
        if (wr) {
            emit_indent();
            fprintf(out, "_VtxProp_%s& operator=(", pn);
            emit_type(f->data.property.type_expr);
            if (class_chain_has_method(ci, wr)) fprintf(out, " v) { _o()->%s(v); return *this; }\n", wr);
            else fprintf(out, " v) { _o()->%s = v; return *this; }\n", wr);
        }
        indent_level -= 2;
        emit_indent();
        fprintf(out, "} %s;\n", pn);
    }
    indent_level -= 2;
    fprintf(out, "};\n");
    cls_vis_cur = -1;
}

static void emit_decl(ASTNode *node) {
    if (!node) return;
    switch (node->type) {
        case NODE_IMPORT: {
            char *path = node->data.import.path;
            if (path[0] == '<')
                fprintf(out, "#include %s\n", path);
            else
                fprintf(out, "#include \"%s\"\n", path);
            break;
        }

        case NODE_CONST_DECL: {
            if (node->data.decl.value && node->data.decl.value->type == NODE_STRING) {
                fprintf(out, "static const char* %s = ", node->data.decl.name);
                emit_expr(node->data.decl.value);
                fprintf(out, ";\n");
            } else {
                fprintf(out, "static constexpr int %s = ", node->data.decl.name);
                emit_expr(node->data.decl.value);
                fprintf(out, ";\n");
            }
            break;
        }

        case NODE_VAR_DECL: {
            ASTNode *te = node->data.decl.type_expr;
            if (node->data.decl.flags == 1 && node->data.decl.value) {
                emit_absolute_decl(node);
            } else if (te && te->type == NODE_ARRAY_TYPE) {
                emit_typed_name(te, node->data.decl.name);
                fprintf(out, ";\n");
            } else if (te && te->type == NODE_POINTER_TYPE) {
                emit_type(te);
                fprintf(out, " %s", node->data.decl.name);
                if (node->data.decl.value) {
                    fprintf(out, " = (");
                    emit_type(te);
                    fprintf(out, ")");
                    emit_expr(node->data.decl.value);
                }
                fprintf(out, ";\n");
            } else if (te && (te->type == NODE_PROC_TYPE || te->type == NODE_FUNC_TYPE)) {
                if (te->type == NODE_FUNC_TYPE && te->data.proc_type.return_type)
                    emit_type(te->data.proc_type.return_type);
                else
                    fprintf(out, "void");
                fprintf(out, " (*%s)(", node->data.decl.name);
                ASTNode *pp = te->data.proc_type.params;
                int first = 1;
                while (pp) {
                    if (!first) fprintf(out, ", ");
                    int is_ref = (int)(intptr_t)pp->data.decl.value;
                    emit_type(pp->data.decl.type_expr);
                    if (is_ref) fprintf(out, "&");
                    fprintf(out, " %s", pp->data.decl.name);
                    first = 0;
                    pp = pp->next;
                }
                if (first) fprintf(out, "void");
                fprintf(out, ")");
                if (node->data.decl.value) {
                    fprintf(out, " = ");
                    emit_expr(node->data.decl.value);
                }
                fprintf(out, ";\n");
            } else {
                emit_type(te);
                fprintf(out, " %s", node->data.decl.name);
                if (node->data.decl.value) {
                    fprintf(out, " = (");
                    emit_type(te);
                    fprintf(out, ")");
                    emit_expr(node->data.decl.value);
                }
                fprintf(out, ";\n");
            }
            break;
        }

        case NODE_TYPE_DECL: {
            ASTNode *te = node->data.decl.type_expr;
            if (te && te->type == NODE_RECORD_DECL) {
                fprintf(out, "typedef struct {\n");
                indent_level += 2;
                ASTNode *f = te->data.record.fields;
                while (f) {
                    emit_indent();
                    emit_typed_name(f->data.decl.type_expr, f->data.decl.name);
                    fprintf(out, ";\n");
                    f = f->next;
                }
                indent_level -= 2;
                fprintf(out, "} %s;\n", node->data.decl.name);
            }
            else if (te && te->type == NODE_CLASS_DECL) {
                emit_class(te);
            }
            else if (te && (te->type == NODE_PROC_TYPE || te->type == NODE_FUNC_TYPE)) {
                fprintf(out, "typedef ");
                if (te->type == NODE_FUNC_TYPE && te->data.proc_type.return_type)
                    emit_type(te->data.proc_type.return_type);
                else
                    fprintf(out, "void");
                fprintf(out, " (*%s)(", node->data.decl.name);
                ASTNode *pp = te->data.proc_type.params;
                int first = 1;
                while (pp) {
                    if (!first) fprintf(out, ", ");
                    int is_ref = (int)(intptr_t)pp->data.decl.value;
                    emit_type(pp->data.decl.type_expr);
                    if (is_ref) fprintf(out, "&");
                    fprintf(out, " %s", pp->data.decl.name);
                    first = 0;
                    pp = pp->next;
                }
                if (first) fprintf(out, "void");
                fprintf(out, ");\n");
            }
            else if (te && te->type == NODE_ARRAY_TYPE) {
                fprintf(out, "typedef ");
                emit_typed_name(te, node->data.decl.name);
                fprintf(out, ";\n");
            }
            else {
                fprintf(out, "typedef ");
                emit_type(te);
                fprintf(out, " %s;\n", node->data.decl.name);
            }
            break;
        }

        case NODE_FUNC_DECL:
        case NODE_PROC_DECL: {
            int is_ctor = (strcmp(node->data.func.name, "Constructor") == 0);
            int is_dtor = (strcmp(node->data.func.name, "Destructor") == 0);

            if (node->data.func.is_method) {
                if (is_ctor) {
                    fprintf(out, "%s::%s(", node->data.func.class_name, node->data.func.class_name);
                } else if (is_dtor) {
                    fprintf(out, "%s::~%s(", node->data.func.class_name, node->data.func.class_name);
                } else {
                    if (node->data.func.return_type) {
                        emit_type(node->data.func.return_type);
                        fprintf(out, " %s::%s(", node->data.func.class_name, node->data.func.name);
                    } else {
                        fprintf(out, "void %s::%s(", node->data.func.class_name, node->data.func.name);
                    }
                }
            } else {
                if (is_ctor || is_dtor) {
                    fprintf(stderr, "Error: Constructor/Destructor must be methods of a class.\n");
                    exit(1);
                }
                if (node->data.func.return_type) {
                    emit_type(node->data.func.return_type);
                    fprintf(out, " %s(", node->data.func.name);
                } else {
                    fprintf(out, "void %s(", node->data.func.name);
                }
            }

            ASTNode *p = node->data.func.params;
            int first = 1;
            while (p) {
                if (!first) fprintf(out, ", ");
                int is_ref = (int)(intptr_t)p->data.decl.value;
                ASTNode *te = p->data.decl.type_expr;
                if (te && te->type == NODE_ARRAY_TYPE) {
                    emit_type(te->data.array_type.base);
                    if (is_ref) fprintf(out, "*& %s", p->data.decl.name);
                    else fprintf(out, " %s[]", p->data.decl.name);
                } else if (is_ref) {
                    emit_type(te);
                    fprintf(out, "& %s", p->data.decl.name);
                } else {
                    emit_type(te);
                    fprintf(out, " %s", p->data.decl.name);
                }
                first = 0;
                p = p->next;
            }
            fprintf(out, ") ");
            if (is_ctor && node->data.func.is_method && node->data.func.body &&
                node->data.func.body->type == NODE_BLOCK) {
                ASTNode *fs = node->data.func.body->data.block.stmt_list;
                while (fs && fs->type == NODE_VAR_DECL) fs = fs->next;
                ClassInfo *ci = find_class(node->data.func.class_name);
                if (fs && fs->type == NODE_INHERITED && ci && ci->base) {
                    fprintf(out, ": %s(", ci->base);
                    for (ASTNode *a = fs->data.new_stmt.args; a; a = a->next) { emit_expr(a); if (a->next) fprintf(out, ", "); }
                    fprintf(out, ") ");
                    fs->data.new_stmt.var = (ASTNode*)1;
                }
            }
            if (node->data.func.body) {
                in_function = 1;
                current_class_name = node->data.func.is_method ? node->data.func.class_name : NULL;
                current_function_name = node->data.func.name;
                g_scope_params = node->data.func.params;
                g_scope_body = (node->data.func.body && node->data.func.body->type == NODE_BLOCK) ? node->data.func.body->data.block.stmt_list : NULL;
                if (node->type == NODE_FUNC_DECL && node->data.func.return_type) {
                    emit_line("{");
                    indent_level += 2;
                    emit_indent();
                    emit_type(node->data.func.return_type);
                    fprintf(out, " _result = ");
                    ASTNode *rt = node->data.func.return_type;
                    if (rt && rt->type == NODE_SIMPLE_TYPE &&
                        strcmp(rt->data.simple_type.name, "String") == 0)
                        fprintf(out, "\"\";\n");
                    else
                        fprintf(out, "0;\n");
                    if (node->data.func.body->type == NODE_BLOCK) {
                        ASTNode *s = node->data.func.body->data.block.stmt_list;
                        while (s) { emit_stmt(s); s = s->next; }
                    } else {
                        emit_stmt(node->data.func.body);
                    }
                    emit_indent();
                    fprintf(out, "return _result;\n");
                    indent_level -= 2;
                    emit_line("}");
                } else {
                    emit_stmt(node->data.func.body);
                }
                in_function = 0;
                current_function_name = NULL;
                current_class_name = NULL;
                g_scope_params = NULL;
                g_scope_body = NULL;
            } else {
                emit_line("{ /* body not parsed */ }");
            }
            break;
        }

        default:
            break;
    }
}

static const char *g_cur_ns = NULL;
static void ns_close(void) {
    if (g_cur_ns) {
        fprintf(out, "} // namespace %s\nusing namespace %s;\n", g_cur_ns, g_cur_ns);
        g_cur_ns = NULL;
    }
}
static void ns_enter(const char *name) {
    int same = (name == NULL && g_cur_ns == NULL) || (name && g_cur_ns && strcmp(name, g_cur_ns) == 0);
    if (same) return;
    ns_close();
    if (name) {
        fprintf(out, "namespace %s {\n", name);
        g_cur_ns = name;
    }
}
static void emit_cpp(ASTNode *ast, const char *filename) {
    out = fopen(filename, "w");
    if (!out) { fprintf(stderr, "Cannot open %s\n", filename); return; }
    indent_level = 0;

    fprintf(out, "// Generated by Vertex Compiler\n");
    fprintf(out, "// The Peak of Precision.\n\n");
    fprintf(out, "#include <iostream>\n#include <string>\n#include <cstdlib>\n");
    fprintf(out, "#include <cstring>\n#include <cmath>\n#include <cstddef>\n");
    fprintf(out, "#include <fstream>\n#include <vector>\n#include <cstdint>\n#include <stdexcept>\n#include <sstream>\n#include <type_traits>\n");
    fprintf(out, "#include <cctype>\n#include <cstdio>\n");
    fprintf(out, "#if defined(__GNUC__)\n#pragma GCC diagnostic ignored \"-Winvalid-offsetof\"\n#endif\n\n");
    fprintf(out,
        "/* Input(v): reads one line and converts it to the type of v */\n"
        "template <typename T> static inline void _vtx_input(T& v) {\n"
        "  std::string line; std::getline(std::cin, line);\n"
        "  if constexpr (std::is_same<T, std::string>::value) { v = line; }\n"
        "  else if constexpr (std::is_same<T, bool>::value) {\n"
        "    std::string l; for (char ch : line) l += (char)tolower((unsigned char)ch);\n"
        "    v = (l == \"1\" || l == \"true\" || l == \"yes\" || l == \"y\" || l == \"t\"); }\n"
        "  else if constexpr (std::is_same<T, char>::value || std::is_same<T, unsigned char>::value) { v = line.empty() ? (T)0 : (T)line[0]; }\n"
        "  else if constexpr (std::is_floating_point<T>::value) { v = (T)std::strtod(line.c_str(), nullptr); }\n"
        "  else if constexpr (std::is_integral<T>::value) { v = (T)std::strtoll(line.c_str(), nullptr, 10); }\n"
        "  else { std::istringstream ss(line); ss >> v; }\n"
        "}\n\n");

    ASTNode *node = ast;
    if (node && node->type == NODE_PROGRAM) {
        node = node->data.block.stmt_list;
    }
    collect_info(node);

    ASTNode *cur = node;
    int has_windows = 0;
    while (cur) {
        if (cur->type == NODE_IMPORT && cur->data.import.path) {
            if (strstr(cur->data.import.path, "windows.h") != NULL) {
                has_windows = 1;
                break;
            }
        }
        cur = cur->next;
    }

    cur = node;
    while (cur) {
        if (cur->type == NODE_IMPORT) {
            emit_decl(cur);
        }
        cur = cur->next;
    }

    if (has_windows) {
        fprintf(out, "\n/* Vertex string bridge */\n");
        fprintf(out, "#ifdef _WIN32\n");
        fprintf(out, "inline BOOL Vtx_SetWindowText(HWND h, const std::string& s) "
                     "{ return ::SetWindowTextA(h, s.c_str()); }\n");
        fprintf(out, "inline BOOL Vtx_SetWindowText(HWND h, const char* s) "
                     "{ return ::SetWindowTextA(h, s); }\n");
        fprintf(out, "inline int Vtx_MessageBox(HWND h, const std::string& t, "
                     "const std::string& c, UINT u) "
                     "{ return ::MessageBoxA(h, t.c_str(), c.c_str(), u); }\n");
        fprintf(out, "inline int Vtx_MessageBox(HWND h, const char* t, "
                     "const char* c, UINT u) "
                     "{ return ::MessageBoxA(h, t, c, u); }\n");
        fprintf(out, "#define SetWindowTextA Vtx_SetWindowText\n");
        fprintf(out, "#define MessageBoxA Vtx_MessageBox\n");
        fprintf(out, "#endif\n\n");
    }

    cur = node;
    {
        const char *unit = NULL;
        while (cur) {
            if (cur->type == NODE_UNIT_BEGIN) unit = cur->data.import.path;
            else if (cur->type == NODE_UNIT_END) unit = NULL;
            else if (cur->type == NODE_CONST_DECL ||
                     cur->type == NODE_TYPE_DECL || cur->type == NODE_VAR_DECL) {
                ns_enter(unit);
                emit_decl(cur);
                fprintf(out, "\n");
            }
            cur = cur->next;
        }
        ns_close();
    }
    cur = node;
    {
        const char *unit = NULL;
        while (cur) {
            if (cur->type == NODE_UNIT_BEGIN) unit = cur->data.import.path;
            else if (cur->type == NODE_UNIT_END) unit = NULL;
            else if (cur->type == NODE_FUNC_DECL || cur->type == NODE_PROC_DECL) {
                ns_enter(unit);
                emit_decl(cur);
                fprintf(out, "\n");
            }
            cur = cur->next;
        }
        ns_close();
    }

    fprintf(out, "int main() {\n");
    indent_level += 2;

    cur = node;
    while (cur) {
        if (cur->type == NODE_MAIN_BODY) {
            emit_stmt(cur);
            break;
        }
        cur = cur->next;
    }

    indent_level -= 2;
    fprintf(out, "  return 0;\n}\n");
    fclose(out);
    printf("Generated: %s\n", filename);
}

/* ================== Preprocessor ================== */

static int preprocess_depth = 0;
static char g_main_dir[1024] = "";
static char g_exe_dir[1024] = "";
static char *g_imported[256];
static int g_nimported = 0;

static void dir_of(const char *path, char *dst, size_t cap) {
    dst[0] = '\0';
    const char *a = strrchr(path, '/'), *b = strrchr(path, '\\');
    const char *sep = a > b ? a : b;
    if (!sep) return;
    size_t n = (size_t)(sep - path) + 1;
    if (n >= cap) return;
    memcpy(dst, path, n);
    dst[n] = '\0';
}
static int file_exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (f) { fclose(f); return 1; }
    return 0;
}
/* look for an imported file: as written, next to the main source, next to the compiler */
static char *resolve_import(const char *fname) {
    char buf[2200];
    if (file_exists(fname)) return strdup(fname);
    if (g_main_dir[0]) {
        snprintf(buf, sizeof(buf), "%s%s", g_main_dir, fname);
        if (file_exists(buf)) return strdup(buf);
    }
    if (g_exe_dir[0]) {
        snprintf(buf, sizeof(buf), "%s%s", g_exe_dir, fname);
        if (file_exists(buf)) return strdup(buf);
    }
    return strdup(fname);
}
static int same_path_ci(const char *a, const char *b) {
    while (*a && *b) {
        char x = (char)tolower((unsigned char)*a), y = (char)tolower((unsigned char)*b);
        if (x == '\\') x = '/';
        if (y == '\\') y = '/';
        if (x != y) return 0;
        a++; b++;
    }
    return *a == *b;
}
static int already_imported(const char *path) {
    char full[4096];
#ifdef _WIN32
    if (!_fullpath(full, path, sizeof(full))) snprintf(full, sizeof(full), "%s", path);
#else
    if (!realpath(path, full)) snprintf(full, sizeof(full), "%s", path);
#endif
    for (int i = 0; i < g_nimported; i++)
        if (same_path_ci(g_imported[i], full)) return 1;
    if (g_nimported < 256) g_imported[g_nimported++] = strdup(full);
    return 0;
}
/* does this file start with "Unit Name;" (ignoring comments)? */
static int file_declares_unit(const char *d) {
    while (*d) {
        if (isspace((unsigned char)*d)) { d++; continue; }
        if (*d == '{') { while (*d && *d != '}') d++; if (*d) d++; continue; }
        if (d[0] == '/' && d[1] == '/') { while (*d && *d != '\n') d++; continue; }
        break;
    }
    return strncmp(d, "Unit", 4) == 0 && isspace((unsigned char)d[4]);
}

/* Append raw bytes to dynamic buffer */
static void pp_append(char **buf, size_t *len, const char *data, size_t n) {
    if (n == 0) return;
    char *nb = realloc(*buf, *len + n + 1);
    if (!nb) { fprintf(stderr, "Out of memory\n"); exit(1); }
    *buf = nb;
    memcpy(*buf + *len, data, n);
    *len += n;
    (*buf)[*len] = '\0';
}

static void pp_append_str(char **buf, size_t *len, const char *s) {
    pp_append(buf, len, s, strlen(s));
}

static void pp_append_char(char **buf, size_t *len, char c) {
    pp_append(buf, len, &c, 1);
}

static char *preprocess_file(const char *filename) {
    if (preprocess_depth > 32) {
        fprintf(stderr, "Error: import nesting too deep (possible circular Import of %s)\n", filename);
        exit(1);
    }
    preprocess_depth++;

    FILE *f = fopen(filename, "rb");
    if (!f) {
        fprintf(stderr, "Cannot open file: %s\n", filename);
        exit(1);
    }
    fseek(f, 0, SEEK_END);
    long flen = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *data = malloc((size_t)flen + 1);
    if (!data) { fclose(f); fprintf(stderr, "Out of memory\n"); exit(1); }
    size_t nread = fread(data, 1, (size_t)flen, f);
    data[nread] = '\0';
    fclose(f);

    char *result = NULL;
    size_t result_len = 0;

    /* The standard libraries are units even when the file has no "Unit" line,
       so existing copies of vcl.vtx / console.vtx / math.vtx keep working unchanged. */
    const char *implicit_unit = NULL;
    if (preprocess_depth > 1 && !file_declares_unit(data)) {
        const char *a = strrchr(filename, '/'), *b = strrchr(filename, '\\');
        const char *base = (a > b ? a : b);
        base = base ? base + 1 : filename;
        if (ci_equal(base, "vcl.vtx")) implicit_unit = "VCL";
        else if (ci_equal(base, "console.vtx")) implicit_unit = "Console";
        else if (ci_equal(base, "math.vtx")) implicit_unit = "Math";
        if (implicit_unit) {
            pp_append_str(&result, &result_len, "Unit ");
            pp_append_str(&result, &result_len, implicit_unit);
            pp_append_str(&result, &result_len, ";\n");
        }
    }

    /* Start of this file */
    {
        char *esc = escape_for_line_directive(filename);
        char dir[2048];
        snprintf(dir, sizeof(dir), "#line 1 \"%s\"\n", esc ? esc : filename);
        pp_append_str(&result, &result_len, dir);
        free(esc);
    }

    /* Track ORIGINAL line number in THIS file (not combined buffer) */
    int src_line = 1;
    const char *ptr = data;

    while (*ptr) {
        /* Block comment { ... } — copy as-is, count newlines for src_line */
        if (*ptr == '{') {
            pp_append_char(&result, &result_len, *ptr++);
            while (*ptr && *ptr != '}') {
                if (*ptr == '\n') src_line++;
                pp_append_char(&result, &result_len, *ptr++);
            }
            if (*ptr == '}')
                pp_append_char(&result, &result_len, *ptr++);
            continue;
        }

        /* Line comment // ... */
        if (*ptr == '/' && ptr[1] == '/') {
            while (*ptr && *ptr != '\n')
                pp_append_char(&result, &result_len, *ptr++);
            continue;
        }

        /* Newline in source → bump src_line */
        if (*ptr == '\n') {
            pp_append_char(&result, &result_len, *ptr++);
            src_line++;
            continue;
        }

        /* Import "file.vtx";  or  Import <header>; */
        if (strncmp(ptr, "Import", 6) == 0 &&
            (ptr[6] == ' ' || ptr[6] == '\t' || ptr[6] == '"' || ptr[6] == '<')) {
            const char *start = ptr;
            ptr += 6;
            while (*ptr == ' ' || *ptr == '\t') ptr++;

            if (*ptr == '"') {
                ptr++;
                const char *fname_start = ptr;
                while (*ptr && *ptr != '"' && *ptr != '\n') ptr++;
                if (*ptr == '"') {
                    char *fname = my_strndup(fname_start, (size_t)(ptr - fname_start));
                    ptr++; /* closing quote */
                    while (*ptr == ' ' || *ptr == '\t' || *ptr == ';') ptr++;

                    char *dot = strrchr(fname, '.');
                    if (dot && strcmp(dot, ".vtx") == 0) {
                        /* Expand imported .vtx (it brings its own #line markers); each file only once */
                        char *rpath = resolve_import(fname);
                        if (!already_imported(rpath)) {
                            char *imported = preprocess_file(rpath);
                            if (imported) {
                                pp_append_str(&result, &result_len, imported);
                                free(imported);
                            }
                        }
                        free(rpath);
                        /* Consume the rest of the Import line (including its newline)
                           so parent line numbers stay in sync. */
                        while (*ptr && *ptr != '\n')
                            ptr++;
                        if (*ptr == '\n') {
                            ptr++;
                            src_line++;
                        }
                        /* Next content belongs to src_line */
                        {
                            char restore[1024];
                            {
                                char *esc = escape_for_line_directive(filename);
                                char restore[2048];
                                snprintf(restore, sizeof(restore),
                                         "#line %d \"%s\"\n", src_line, esc ? esc : filename);
                                pp_append_str(&result, &result_len, restore);
                                free(esc);
                            }
                        }
                        free(fname);
                        continue;
                    }
                    /* Quoted non-.vtx — keep as system-ish include line */
                    {
                        size_t line_len = (size_t)(ptr - start);
                        pp_append(&result, &result_len, start, line_len);
                    }
                    free(fname);
                    continue;
                }
                /* Malformed — fall through and copy one char */
                ptr = start;
            } else if (*ptr == '<') {
                while (*ptr && *ptr != '>' && *ptr != '\n') ptr++;
                if (*ptr == '>') ptr++;
                while (*ptr == ' ' || *ptr == '\t' || *ptr == ';') ptr++;
                {
                    size_t line_len = (size_t)(ptr - start);
                    pp_append(&result, &result_len, start, line_len);
                }
                continue;
            }
            /* Not a real Import form — copy 'I' and continue */
            ptr = start;
        }

        /* Ordinary character */
        pp_append_char(&result, &result_len, *ptr++);
    }

    if (implicit_unit || file_declares_unit(data)) pp_append_str(&result, &result_len, "\nEndUnit;\n");
    free(data);
    if (!result) {
        result = malloc(1);
        result[0] = '\0';
    }
    preprocess_depth--;
    return result;
}


/* ================== Main ================== */

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: vertexc <input.vtx>\n");
        fprintf(stderr, "vertexc 1.3 (inheritance, properties, units, typed Input, friendlier errors)\n");
        return 1;
    }

    if (strcmp(argv[1], "--version") == 0 || strcmp(argv[1], "-v") == 0) {
        printf("vertexc 1.3\n");
        return 0;
    }
    dir_of(argv[1], g_main_dir, sizeof(g_main_dir));
    dir_of(argv[0], g_exe_dir, sizeof(g_exe_dir));
    char *preprocessed = preprocess_file(argv[1]);

    Lexer lex;
    lex.src = preprocessed;
    lex.pos = 0;
    lex.line = 1;
    lex.orig_line = 1;
    lex.filename = strdup(argv[1]);
    lex.filename_owned = 1;

    Parser p;
    p.lex = &lex;
    p.prev_line = 0; p.prev_col_end = 0; p.prev_file = NULL;
    p.current = get_token(p.lex);

    ASTNode *ast = parse_program(&p);

    if (error_count > 0) {
        fprintf(stderr, "\n%d error(s) found. Compilation failed.\n", error_count);
        free(preprocessed);
        return 1;
    }

    if (!ast) {
        fprintf(stderr, "Parsing failed.\n");
        free(preprocessed);
        return 1;
    }

    emit_cpp(ast, "output.cpp");

    free(preprocessed);
    if (lex.filename_owned && lex.filename)
        free(lex.filename);
    return 0;
}