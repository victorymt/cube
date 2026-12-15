#include "core/debug_dsl.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct DslHarness {
  bool gate;
  unsigned reads;
  int commandCount;
  char commands[8][DEBUG_DSL_MAX_COMMAND_TEXT];
  const char *failCommand;
} DslHarness;

static bool ResolveValue(void *userData, const char *name,
                         DebugDslValue *outValue, DebugDslError *outError) {
  DslHarness *harness = userData;
  (void)outError;
  if (strcmp(name, "inventory.count.145") == 0) {
    *outValue = (DebugDslValue){.type = DEBUG_DSL_VALUE_NUMBER, .as.number = 3};
    return true;
  }
  if (strcmp(name, "counter") == 0) {
    *outValue = (DebugDslValue){.type = DEBUG_DSL_VALUE_NUMBER,
                                .as.number = ++harness->reads};
    return true;
  }
  if (strcmp(name, "gate") == 0) {
    *outValue = (DebugDslValue){.type = DEBUG_DSL_VALUE_BOOL,
                                .as.boolean = harness->gate};
    return true;
  }
  if (strcmp(name, "world.ready") == 0) {
    *outValue =
        (DebugDslValue){.type = DEBUG_DSL_VALUE_BOOL, .as.boolean = true};
    return true;
  }
  if (strcmp(name, "player.position") == 0) {
    *outValue = (DebugDslValue){.type = DEBUG_DSL_VALUE_VEC3,
                                .as.vec3 = {8.0, 12.0, -4.0}};
    return true;
  }
  return false;
}

static DebugDslCommandResult RunCommand(void *userData, const char *commandText,
                                        DebugDslError *outError) {
  DslHarness *harness = userData;
  if (harness->failCommand && strcmp(commandText, harness->failCommand) == 0) {
    outError->code = DEBUG_DSL_ERROR_CALLBACK;
    snprintf(outError->message, sizeof(outError->message), "rejected command");
    return DEBUG_DSL_COMMAND_ERROR;
  }
  assert(harness->commandCount < 8);
  snprintf(harness->commands[harness->commandCount],
           sizeof(harness->commands[harness->commandCount]), "%s", commandText);
  harness->commandCount++;
  return DEBUG_DSL_COMMAND_COMPLETE;
}

static DebugDslExecutor *ParseExecutor(const char *source, DslHarness *harness,
                                       DebugDslScript **outScript) {
  DebugDslError error;
  assert(DebugDslParse(source, outScript, &error));
  DebugDslExecutor *executor = DebugDslExecutorCreate(
      *outScript, (DebugDslCallbacks){.userData = harness,
                                      .resolve = ResolveValue,
                                      .command = RunCommand});
  assert(executor);
  return executor;
}

static DebugDslStepResult RunToEnd(DebugDslExecutor *executor,
                                   DebugDslError *error) {
  for (unsigned step = 0u; step < DEBUG_DSL_MAX_EXECUTION_STEPS + 2u;
       step++) {
    DebugDslStepResult result = DebugDslExecutorStep(executor, error);
    if (result != DEBUG_DSL_STEP_RUNNING)
      return result;
  }
  assert(!"DSL executor did not finish");
  return DEBUG_DSL_STEP_ERROR;
}

static void TestValuesExpressionsRepeatAndExit(void) {
  const char *source = "# values and precedence\r\n"
                       "let base = 2 + 3 * 4\r\n"
                       "let position = [1, 2 + 3, 6] * 2\r\n"
                       "let label = \"hello\\nworld\"\r\n"
                       "assert inventory.count.145 * .5 == 1.5\r\n"
                       "assert base == 14\r\n"
                       "assert position.x == 2 && position.y == 10\r\n"
                       "assert label == \"hello\\nworld\"\r\n"
                       "assert world.ready && player.position.z == -4\r\n"
                       "assert false && missing || true\r\n"
                       "repeat 2 {\r\n"
                       "  emit ${base} ${position.z}\r\n"
                       "}\r\n"
                       "exit";
  DslHarness harness = {0};
  DebugDslScript *script = NULL;
  DebugDslExecutor *executor = ParseExecutor(source, &harness, &script);
  assert(DebugDslScriptIsBatch(script));
  DebugDslError error;
  assert(RunToEnd(executor, &error) == DEBUG_DSL_STEP_EXIT);
  assert(error.code == DEBUG_DSL_ERROR_NONE);
  assert(harness.commandCount == 2);
  assert(strcmp(harness.commands[0], "emit 14 12") == 0);
  assert(strcmp(harness.commands[1], "emit 14 12") == 0);
  assert(DebugDslExecutorFinished(executor));
  assert(!DebugDslExecutorFailed(executor));
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);
}

static void TestTextualOperatorsVec3AndSemicolons(void) {
  const char *source = "let position = vec3(1, 2 + 3, 6) * 2;\n"
                       "assert true and not false;\n"
                       "assert false or position.x == 2 and "
                       "position.y == 10;\n"
                       "assert false and missing or true;\n"
                       "emit ${position.x} ${position.y} ${position.z};\n"
                       "repeat 1 {\n"
                       "  nested;\n"
                       "};\n";
  DslHarness harness = {0};
  DebugDslScript *script = NULL;
  DebugDslExecutor *executor = ParseExecutor(source, &harness, &script);
  DebugDslError error;
  assert(RunToEnd(executor, &error) == DEBUG_DSL_STEP_COMPLETE);
  assert(harness.commandCount == 2);
  assert(strcmp(harness.commands[0], "emit 2 10 12") == 0);
  assert(strcmp(harness.commands[1], "nested") == 0);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);
}

static void TestInterpolationFormattingAndLimits(void) {
  DslHarness harness = {0};
  DebugDslScript *script = NULL;
  DebugDslExecutor *executor = ParseExecutor(
      "let label = \"ready\"\n"
      "emit ${label} ${world.ready} ${player.position}\n",
      &harness, &script);
  DebugDslError error;
  assert(RunToEnd(executor, &error) == DEBUG_DSL_STEP_COMPLETE);
  assert(harness.commandCount == 1);
  assert(strcmp(harness.commands[0], "emit ready true [8,12,-4]") == 0);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);

  char label[301], source[400], expected[400];
  memset(label, 'z', sizeof(label) - 1);
  label[sizeof(label) - 1] = '\0';
  snprintf(source, sizeof(source), "let x = \"%s\"\nemit ${\"a\\\"}b\"} ${x}", label);
  snprintf(expected, sizeof(expected), "emit a\"}b %s", label);
  DslHarness strings = {0};
  executor = ParseExecutor(source, &strings, &script);
  assert(RunToEnd(executor, &error) == DEBUG_DSL_STEP_COMPLETE);
  assert(strings.commandCount == 1 && !strcmp(strings.commands[0], expected));
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);

  executor = ParseExecutor("emit ${world.ready", &harness, &script);
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_ERROR);
  assert(error.code == DEBUG_DSL_ERROR_SYNTAX);
  assert(strstr(error.message, "unterminated command interpolation") != NULL);
  assert(harness.commandCount == 1);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);

  executor = ParseExecutor("emit ${missing_value}", &harness, &script);
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_ERROR);
  assert(error.code == DEBUG_DSL_ERROR_UNDEFINED);
  assert(harness.commandCount == 1);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);

  char longCommand[DEBUG_DSL_MAX_COMMAND_TEXT + 32u];
  size_t prefixLength = strlen("emit ");
  memcpy(longCommand, "emit ", prefixLength);
  memset(longCommand + prefixLength, 'x', DEBUG_DSL_MAX_COMMAND_TEXT);
  longCommand[prefixLength + DEBUG_DSL_MAX_COMMAND_TEXT] = '\0';
  executor = ParseExecutor(longCommand, &harness, &script);
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_ERROR);
  assert(error.code == DEBUG_DSL_ERROR_LIMIT);
  assert(strstr(error.message, "expanded command exceeds") != NULL);
  assert(harness.commandCount == 1);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);
}

static void TestWaitCompletionAndTimeout(void) {
  DslHarness harness = {0};
  DebugDslScript *script = NULL;
  DebugDslExecutor *executor =
      ParseExecutor("wait until gate timeout 3\nready", &harness, &script);
  assert(!DebugDslScriptIsBatch(script));
  DebugDslError error;
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_RUNNING);
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_RUNNING);
  harness.gate = true;
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_RUNNING);
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_RUNNING);
  assert(RunToEnd(executor, &error) == DEBUG_DSL_STEP_COMPLETE);
  assert(harness.commandCount == 1);
  assert(strcmp(harness.commands[0], "ready") == 0);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);

  harness = (DslHarness){0};
  executor =
      ParseExecutor("wait until gate timeout 2\nnever", &harness, &script);
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_RUNNING);
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_RUNNING);
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_ERROR);
  assert(error.code == DEBUG_DSL_ERROR_TIMEOUT);
  assert(error.line == 1u);
  assert(harness.commandCount == 0);
  assert(DebugDslExecutorFailed(executor));
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);
}

static void TestWaitFrames(void) {
  DslHarness harness = {0};
  DebugDslScript *script = NULL;
  DebugDslError error;
  DebugDslExecutor *executor = ParseExecutor(
      "let frames = 1\nrepeat 2 {\n  wait frames frames + 1;\n  ready\n}\nexit",
      &harness, &script);
  // let, repeat, then two iterations of wait + two idle ticks + ready.
  for (int tick = 1; tick <= 10; tick++) {
    assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_RUNNING);
    assert(harness.commandCount == (tick - 2) / 4);
  }
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_EXIT);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);

  executor = ParseExecutor("wait frames 36000\nexit", &harness, &script);
  for (unsigned i = 0; i <= DEBUG_DSL_MAX_TIMEOUT_FRAMES; i++)
    assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_RUNNING);
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_EXIT);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);

  const char *bad[] = {"wait frames 0", "wait frames -1", "wait frames 1.5",
                       "wait frames 36001", "wait frames false"};
  for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
    executor = ParseExecutor(bad[i], &harness, &script);
    assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_ERROR);
    assert(error.code == DEBUG_DSL_ERROR_LIMIT);
    assert(strstr(error.message, "wait frames"));
    DebugDslExecutorDestroy(executor);
    DebugDslScriptDestroy(script);
  }
}

static void TestConditionDiagnostics(void) {
  DslHarness harness = {0};
  DebugDslScript *script = NULL;
  DebugDslError error;
  DebugDslExecutor *executor = ParseExecutor(
      "let limit = 20\n  assert player.position.y + counter >= limit;",
      &harness, &script);
  assert(RunToEnd(executor, &error) == DEBUG_DSL_STEP_ERROR);
  assert(error.code == DEBUG_DSL_ERROR_ASSERTION);
  assert(error.line == 2u && error.column == 3u && harness.reads == 1u);
  assert(strstr(error.message, "player.position.y + counter >= limit"));
  assert(strstr(error.message, "left=13 right=20"));
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);

  harness.reads = 0u;
  executor = ParseExecutor("wait until counter == 9 timeout 2", &harness, &script);
  assert(RunToEnd(executor, &error) == DEBUG_DSL_STEP_ERROR);
  assert(error.code == DEBUG_DSL_ERROR_TIMEOUT && harness.reads == 3u);
  assert(strstr(error.message, "timed out after 2 frames"));
  assert(strstr(error.message, "counter == 9"));
  assert(strstr(error.message, "left=3 right=9"));
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);

  harness.reads = 0u;
  executor = ParseExecutor("wait until counter == 3 timeout 2", &harness, &script);
  assert(RunToEnd(executor, &error) == DEBUG_DSL_STEP_COMPLETE);
  assert(error.code == DEBUG_DSL_ERROR_NONE && harness.reads == 3u);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);

  executor = ParseExecutor("assert gate && counter > 2", &harness, &script);
  assert(RunToEnd(executor, &error) == DEBUG_DSL_STEP_ERROR);
  assert(error.code == DEBUG_DSL_ERROR_ASSERTION && harness.reads == 3u);
  assert(strstr(error.message, "gate && counter > 2"));
  assert(!strstr(error.message, "right="));
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);

  executor = ParseExecutor("assert \"a\\n\\t\\r\" == \"b\"", &harness, &script);
  assert(RunToEnd(executor, &error) == DEBUG_DSL_STEP_ERROR);
  assert(error.code == DEBUG_DSL_ERROR_ASSERTION);
  assert(!strpbrk(error.message, "\n\r\t"));
  assert(strstr(error.message, "left=\"a\\n\\t\\r\" right=\"b\""));
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);
}

static void TestExecutionErrors(void) {
  DslHarness harness = {0};
  DebugDslScript *script = NULL;
  DebugDslExecutor *executor =
      ParseExecutor("assert 1 == 2\nafter\nexit", &harness, &script);
  DebugDslError error;
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_ERROR);
  assert(error.code == DEBUG_DSL_ERROR_ASSERTION);
  assert(error.line == 1u);
  assert(harness.commandCount == 0);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);

  executor = ParseExecutor("assert 1 / 0 == 0", &harness, &script);
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_ERROR);
  assert(error.code == DEBUG_DSL_ERROR_DIVIDE_BY_ZERO);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);

  executor = ParseExecutor("assert unknown", &harness, &script);
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_ERROR);
  assert(error.code == DEBUG_DSL_ERROR_UNDEFINED);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);

  harness.failCommand = "reject";
  executor = ParseExecutor("reject\nafter", &harness, &script);
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_ERROR);
  assert(error.code == DEBUG_DSL_ERROR_CALLBACK);
  assert(error.line == 1u);
  assert(harness.commandCount == 0);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);

  executor = ParseExecutor(
      "assert vec3(1e308, 0, 0) * 2 == vec3(0, 0, 0)", &harness, &script);
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_ERROR);
  assert(error.code == DEBUG_DSL_ERROR_LIMIT);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);
}

static void AssertParseError(const char *source, DebugDslErrorCode code,
                             size_t line) {
  DebugDslScript *script = NULL;
  DebugDslError error;
  assert(!DebugDslParse(source, &script, &error));
  assert(!script);
  assert(error.code == code);
  assert(error.line == line);
}

static void TestParseErrorsAndFullParse(void) {
  AssertParseError("repeat 2 {\ncommand", DEBUG_DSL_ERROR_SYNTAX, 1u);
  AssertParseError("repeat 1 {\nexit\n}", DEBUG_DSL_ERROR_SYNTAX, 2u);
  AssertParseError("exit\nafter", DEBUG_DSL_ERROR_SYNTAX, 2u);
  AssertParseError("let bad-name = 1", DEBUG_DSL_ERROR_SYNTAX, 1u);
  AssertParseError("wait frames", DEBUG_DSL_ERROR_SYNTAX, 1u);
  AssertParseError("wait frames 2 timeout 3", DEBUG_DSL_ERROR_SYNTAX, 1u);
  AssertParseError("wait until true", DEBUG_DSL_ERROR_SYNTAX, 1u);
  AssertParseError("wait gate timeout 2", DEBUG_DSL_ERROR_SYNTAX, 1u);
  AssertParseError("assert \"unterminated", DEBUG_DSL_ERROR_SYNTAX, 1u);
  AssertParseError("assert \"unfinished\\", DEBUG_DSL_ERROR_SYNTAX, 1u);
  AssertParseError("let and = true", DEBUG_DSL_ERROR_SYNTAX, 1u);
  AssertParseError("let or = true", DEBUG_DSL_ERROR_SYNTAX, 1u);
  AssertParseError("let not = true", DEBUG_DSL_ERROR_SYNTAX, 1u);
  AssertParseError("let vec3 = true", DEBUG_DSL_ERROR_SYNTAX, 1u);

  char deepExpression[1024] = "assert true";
  for (unsigned index = 0u; index < DEBUG_DSL_MAX_EXPRESSION_DEPTH; index++) {
    strcat(deepExpression, " and true");
  }
  AssertParseError(deepExpression, DEBUG_DSL_ERROR_LIMIT, 1u);

  char deepUnary[1024] = "assert ";
  size_t unaryLength = strlen(deepUnary);
  for (unsigned index = 0u; index <= DEBUG_DSL_MAX_EXPRESSION_DEPTH; index++) {
    deepUnary[unaryLength++] = '!';
  }
  strcpy(deepUnary + unaryLength, "true");
  AssertParseError(deepUnary, DEBUG_DSL_ERROR_LIMIT, 1u);

  DslHarness harness = {0};
  DebugDslScript *script = NULL;
  DebugDslError error;
  assert(!DebugDslParse("first\nrepeat 1 {\n", &script, &error));
  assert(harness.commandCount == 0);
}

static void TestExecutionLimit(void) {
  DslHarness harness = {0};
  DebugDslScript *script = NULL;
  DebugDslExecutor *executor = ParseExecutor(
      "repeat 1000 {\nrepeat 1000 {\nassert true\n}\n}", &harness,
      &script);
  DebugDslError error;
  assert(RunToEnd(executor, &error) == DEBUG_DSL_STEP_ERROR);
  assert(error.code == DEBUG_DSL_ERROR_LIMIT);
  assert(strstr(error.message, "execution exceeds") != NULL);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);
}

static void TestRepeatLimitsAndZero(void) {
  DslHarness harness = {0};
  DebugDslScript *script = NULL;
  DebugDslExecutor *executor =
      ParseExecutor("repeat 0 {\nignored\n}\ndone", &harness, &script);
  DebugDslError error;
  assert(RunToEnd(executor, &error) == DEBUG_DSL_STEP_COMPLETE);
  assert(harness.commandCount == 1);
  assert(strcmp(harness.commands[0], "done") == 0);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);

  executor = ParseExecutor("repeat 3601 {\nignored\n}", &harness, &script);
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_ERROR);
  assert(error.code == DEBUG_DSL_ERROR_LIMIT);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);

  executor = ParseExecutor("repeat 1.5 {\nignored\n}", &harness, &script);
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_ERROR);
  assert(error.code == DEBUG_DSL_ERROR_LIMIT);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);
}

static void TestEmptyScriptAndErrorNames(void) {
  DslHarness harness = {0};
  DebugDslScript *script = NULL;
  DebugDslExecutor *executor = ParseExecutor("\n# empty\n", &harness, &script);
  DebugDslError error;
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_COMPLETE);
  assert(strcmp(DebugDslErrorCodeName(DEBUG_DSL_ERROR_TIMEOUT), "timeout") ==
         0);
  assert(strcmp(DebugDslErrorCodeName((DebugDslErrorCode)999), "unknown") == 0);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);
}

static void TestExitCode(void) {
  DslHarness harness = {0};
  DebugDslScript *script = NULL;
  DebugDslExecutor *executor = ParseExecutor("exit 7", &harness, &script);
  DebugDslError error;
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_EXIT);
  assert(DebugDslExecutorExitCode(executor) == 7);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);

  executor = ParseExecutor("exit 256", &harness, &script);
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_ERROR);
  assert(error.code == DEBUG_DSL_ERROR_LIMIT);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);
}

static void TestSharedEnvironment(void) {
  DslHarness harness = {0};
  DebugDslEnvironment *environment = DebugDslEnvironmentCreate();
  assert(environment);
  DebugDslError error;
  DebugDslScript *script = NULL;
  assert(DebugDslParse("let saved = 42\nlet saved_label = \"persisted\"",
                       &script, &error));
  DebugDslCallbacks callbacks = {.userData = &harness,
                                 .resolve = ResolveValue,
                                 .command = RunCommand};
  DebugDslExecutor *executor =
      DebugDslExecutorCreateInEnvironment(script, callbacks, environment);
  assert(executor);
  assert(RunToEnd(executor, &error) == DEBUG_DSL_STEP_COMPLETE);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);

  assert(DebugDslParse(
      "assert saved == 42\nassert saved_label == \"persisted\"", &script,
      &error));
  executor =
      DebugDslExecutorCreateInEnvironment(script, callbacks, environment);
  assert(executor);
  assert(RunToEnd(executor, &error) == DEBUG_DSL_STEP_COMPLETE);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);

  assert(DebugDslParse("let saved = 7", &script, &error));
  executor =
      DebugDslExecutorCreateInEnvironment(script, callbacks, environment);
  assert(executor);
  assert(DebugDslExecutorStep(executor, &error) == DEBUG_DSL_STEP_ERROR);
  assert(error.code == DEBUG_DSL_ERROR_UNDEFINED);
  assert(strstr(error.message, "already defined") != NULL);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);

  assert(DebugDslParse("assert saved == 42", &script, &error));
  executor =
      DebugDslExecutorCreateInEnvironment(script, callbacks, environment);
  assert(executor);
  assert(RunToEnd(executor, &error) == DEBUG_DSL_STEP_COMPLETE);
  DebugDslExecutorDestroy(executor);
  DebugDslScriptDestroy(script);
  DebugDslEnvironmentDestroy(environment);
}

int main(void) {
  TestValuesExpressionsRepeatAndExit();
  TestTextualOperatorsVec3AndSemicolons();
  TestInterpolationFormattingAndLimits();
  TestWaitCompletionAndTimeout();
  TestWaitFrames();
  TestConditionDiagnostics();
  TestExecutionErrors();
  TestParseErrorsAndFullParse();
  TestExecutionLimit();
  TestRepeatLimitsAndZero();
  TestEmptyScriptAndErrorNames();
  TestExitCode();
  TestSharedEnvironment();
  puts("debug DSL tests passed");
  return 0;
}
