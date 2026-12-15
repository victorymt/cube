/* Emit names and diagnostics from the engine AST. Never execute a scene. */
#include "core/debug_control.h"
#include "core/debug_dsl_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void record(const char *kind, size_t line, size_t column, const char *value) {
    printf("%s\t%zu\t%zu\t%s\n", kind, line, column, value);
}

static void expression(const DebugDslExpression *e) {
    if (!e) return;
    switch (e->kind) {
    case DSL_EXPR_LITERAL: break;
    case DSL_EXPR_VARIABLE: record("ref", e->line, e->column, e->as.variable); break;
    case DSL_EXPR_FIELD: expression(e->as.field.base); break;
    case DSL_EXPR_UNARY: expression(e->as.unary.operand); break;
    case DSL_EXPR_BINARY:
        expression(e->as.binary.left);
        expression(e->as.binary.right);
        break;
    case DSL_EXPR_VEC3:
        for (int i = 0; i < 3; i++) expression(e->as.components[i]);
        break;
    }
}

static void command(const DebugDslStatement *s) {
    const char *text = s->as.command;
    const char *open = strstr(text, "${");
    if (!open) {
        DebugControl control = {0};
        if (strlen(text) >= DEBUG_DSL_MAX_COMMAND_TEXT ||
            DebugControlParseText(&control, text) == DEBUG_CONTROL_COMMAND_INVALID)
            record("error", s->line, s->column, "invalid command or arguments");
        return;
    }
    size_t verb = strcspn(text, " \t");
    if (text + verb <= open)
        printf("verb\t%zu\t%zu\t%.*s\n", s->line, s->column, (int)verb, text);
    while (open) {
        const char *start = open + 2, *end = start;
        bool quoted = false;
        while (*end && (*end != '}' || quoted)) {
            if (quoted && *end == '\\' && end[1]) end++;
            else if (*end == '"') quoted = !quoted;
            end++;
        }
        if (!*end) {
            record("error", s->line, s->column + (open - text), "unterminated interpolation");
            return;
        }
        char *part = DebugDslDuplicateRange(start, end - start);
        if (!part) exit(2);
        DebugDslError error = {0};
        DebugDslExpression *e = DebugDslParseExpression(part, s->line,
                                  s->column + (start - text), &error);
        if (!e) record("error", error.line, error.column, error.message);
        else expression(e);
        DebugDslExpressionDestroy(e);
        free(part);
        open = strstr(end + 1, "${");
    }
}

static void count(const DebugDslExpression *e, unsigned min, unsigned max) {
    expression(e);
    double sign = 1;
    while (e->kind == DSL_EXPR_UNARY && e->as.unary.operation != DSL_TOKEN_BANG) {
        if (e->as.unary.operation == DSL_TOKEN_MINUS) sign *= -1;
        e = e->as.unary.operand;
    }
    if (e->kind != DSL_EXPR_LITERAL) return;
    if (e->as.literal.type == DEBUG_DSL_VALUE_NUMBER) {
        double n = sign * e->as.literal.as.number;
        if (n >= min && n <= max && (unsigned)n == n) return;
    }
    printf("error\t%zu\t%zu\texpected integer %u..%u\n", e->line, e->column, min, max);
}

static void statements(const DebugDslStatement *s) {
    for (; s; s = s->next) {
        switch (s->kind) {
        case DSL_STATEMENT_COMMAND: command(s); break;
        case DSL_STATEMENT_LET:
            expression(s->as.let.value);
            record("let", s->line, s->column, s->as.let.name);
            break;
        case DSL_STATEMENT_ASSERT: expression(s->as.assertion); break;
        case DSL_STATEMENT_WAIT:
            expression(s->as.wait.condition);
            count(s->as.wait.frames, 1, DEBUG_DSL_MAX_TIMEOUT_FRAMES);
            break;
        case DSL_STATEMENT_REPEAT:
            count(s->as.repeat.count, 0, DEBUG_DSL_MAX_REPEAT_COUNT);
            statements(s->as.repeat.body);
            break;
        case DSL_STATEMENT_EXIT: count(s->as.exitCode, 0, 255); break;
        }
    }
}

int main(void) {
    static char source[DEBUG_DSL_MAX_SOURCE_BYTES + 2];
    size_t size = fread(source, 1, sizeof(source) - 1, stdin);
    if (ferror(stdin)) return 2;
    printf("groups\t0\t0\t%s\n", DebugControlCommandGroups());
    DebugDslError error = {0};
    DebugDslScript *script = NULL;
    if (memchr(source, 0, size)) record("error", 1, 1, "NUL byte in scene");
    else if (!DebugDslParse(source, &script, &error))
        record("error", error.line, error.column, error.message);
    else statements(script->statements);
    DebugDslScriptDestroy(script);
    return 0;
}
