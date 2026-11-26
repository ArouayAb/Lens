#!/usr/bin/env python3
"""Adds the logging macros of internal/util/Log.hpp to the functions of internal/.

Every function gets LENS_LOG_BEGIN (with its named parameters) as its first statement and an end: LENS_LOG_END as the last statement of functions
without a result, and every `return` becomes LENS_RETURN / LENS_RETURN_VOID (the result is worked out, logged, and then returned: nothing runs after
the log). Functions that already have a LENS_LOG_BEGIN are left alone, so the tool can be run again after new code was written.

It reads the code with libclang, so it knows what a function, a parameter and a return really are. It needs the Python package `libclang` (pinned in tools/requirements.txt):

    .venv/bin/python tools/instrument_logging.py                              (every .cpp and .mm below internal/)
    .venv/bin/python tools/instrument_logging.py [--dry-run] [files ...]      (or only these files; --dry-run shows what would change)
    (.venv: python3 -m venv .venv && .venv/bin/pip install -r tools/requirements.txt)

It needs build/compile_commands.json (CMake writes it) for the compiler flags. What is not instrumented, on purpose:
  * constexpr functions (they cannot log), functions with a deduced return type, lambdas,
  * header functions with a body of one statement or none (getters), which would only add noise,
  * internal/util/Log.* and internal/util/Errors.hpp (the logging itself).
Levels (see Log.hpp): trace for what runs every frame or draw, info for what is created and destroyed once, debug for everything else.
"""
import json
import os
import re
import shlex
import subprocess
import sys

import clang.cindex as ci

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
INTERNAL = os.path.join(ROOT, "internal")
SKIP_FILES = ("util/Log.hpp", "util/Log.cpp", "util/Errors.hpp")

FUNCTION_KINDS = {ci.CursorKind.FUNCTION_DECL, ci.CursorKind.CXX_METHOD, ci.CursorKind.CONSTRUCTOR, ci.CursorKind.DESTRUCTOR, ci.CursorKind.FUNCTION_TEMPLATE}
STOP_KINDS = FUNCTION_KINDS | {ci.CursorKind.LAMBDA_EXPR, ci.CursorKind.CLASS_DECL, ci.CursorKind.STRUCT_DECL, ci.CursorKind.CLASS_TEMPLATE}
SIMPLE_KINDS = {ci.CursorKind.DECL_REF_EXPR, ci.CursorKind.INTEGER_LITERAL, ci.CursorKind.FLOATING_LITERAL, ci.CursorKind.CXX_BOOL_LITERAL_EXPR,
                ci.CursorKind.CXX_NULL_PTR_LITERAL_EXPR, ci.CursorKind.STRING_LITERAL, ci.CursorKind.CHARACTER_LITERAL}

# --- Which level a function logs at -----------------------------------------------------------------------------------------------------

TRACE_NAMES = re.compile(
    r"^(Mesh::draw|Renderer::(drawFrame|updateUniforms|pipelineFor)|OverlayRenderer::draw|OverlayBuilder::|buildOverlay|overlayLines|overlayFontHeight|"
    r"formatBytes|formatCount|DebugDrawImpl::|DebugRenderer::draw|InputImpl::|Clock::|StatsCollector::|EngineImpl::(beginFrame|endFrame|sampleSlowStats|overlayFrame)|"
    r"updateScripts|gatherLights|GpuTimer::|transitionImage|CommandBuffers::|Synchronization::|Buffer::(write|read)|VulkanBuffer::write|"
    r"VulkanWindowTarget::(beginFrame|endFrame)|VulkanOffscreenTarget::(beginFrame|endFrame)|VulkanCommandList::|check$|resultName|toVk|fromVk|keyName|"
    r"NullCommandList::|NullBuffer::write|GlfwWindow::(pollEvents|size|framebufferSize|contentScale)|Camera::|"
    r"SceneImpl::(transform|exists|hasMesh|meshRenderer|hasCamera|camera|hasLight|light|hasPointLight|pointLight|name|entityCount|forEach|scriptCount|scriptType|"
    r"entitiesWithScripts|scriptNeedsStart|markScriptStarted|scriptAt|activeCamera|ambient|setAmbient|registry|require|toEntity|toEntt|flushDestroyed|destroyLater)|"
    r".*::(Spin|Orbit|FlyCamera)::|(Spin|Orbit|FlyCamera)::)")
INFO_OBJECTS = re.compile(r"^(EngineImpl|GlfwWindow|VulkanDevice|Instance|Device|Swapchain|VulkanWindowTarget|VulkanOffscreenTarget|Allocator|AssetsImpl|SceneImpl|"
                          r"Renderer|NullDevice|MacFullscreen)::~?\1$")
INFO_NAMES = re.compile(r"^(createVulkanDevice|createNullDevice|createDevice|loadSceneFile|importGltf|loadSettingsFile|saveSettingsFile|EngineImpl::applySettings|"
                        r"EngineImpl::putIntoEffect|createEngine)$")


def level_for(name):
    if INFO_OBJECTS.match(name) or INFO_NAMES.match(name):
        return "info"
    if TRACE_NAMES.match(name):
        return "trace"
    return "debug"


# --- Reading the code --------------------------------------------------------------------------------------------------------------------

def compile_arguments(entry):
    args = shlex.split(entry["command"])[1:]
    result, skip = [], False
    for arg in args:
        if skip:
            skip = False
            continue
        if arg in ("-o", "-MF", "-MT"):
            skip = True
            continue
        if arg in ("-c", "-MD") or os.path.abspath(os.path.join(entry["directory"], arg)) == os.path.abspath(entry["file"]):
            continue
        result.append(arg)
    sdk = subprocess.run(["xcrun", "--show-sdk-path"], capture_output=True, text=True).stdout.strip() if sys.platform == "darwin" else None
    resource = subprocess.run(["clang", "-print-resource-dir"], capture_output=True, text=True).stdout.strip()
    result += ["-resource-dir", resource, "-DLENS_LOGGING=1"]
    if sdk:
        result += ["-isysroot", sdk]
    if not any(a == "-x" for a in result):
        result += ["-x", "c++"]
    return result


def qualified_name(cursor):
    parts = []
    node = cursor
    while node is not None and node.kind != ci.CursorKind.TRANSLATION_UNIT:
        if node.kind == ci.CursorKind.NAMESPACE:
            break
        if node.kind in FUNCTION_KINDS | {ci.CursorKind.CLASS_DECL, ci.CursorKind.STRUCT_DECL, ci.CursorKind.CLASS_TEMPLATE}:
            parts.append(node.spelling.split("<")[0] if node.spelling else "?")
        node = node.semantic_parent
    return "::".join(reversed(parts))


def body_of(cursor):
    children = list(cursor.get_children())
    if children and children[-1].kind == ci.CursorKind.COMPOUND_STMT:
        return children[-1]
    return None


def find_returns(node, found):
    for child in node.get_children():
        if child.kind in STOP_KINDS:
            continue
        if child.kind == ci.CursorKind.RETURN_STMT:
            found.append(child)
        find_returns(child, found)
    return found


def unwrap(expr):
    while expr.kind in (ci.CursorKind.UNEXPOSED_EXPR, ci.CursorKind.PAREN_EXPR):
        inner = list(expr.get_children())
        if len(inner) != 1:
            break
        expr = inner[0]
    return expr


class Source:
    def __init__(self, path):
        self.path = path
        self.data = open(path, "rb").read()
        self.edits = []  # (start, end, text), applied from the back

    def text(self, start, end):
        return self.data[start:end].decode("utf-8")

    def line_indent(self, offset):
        start = self.data.rfind(b"\n", 0, offset) + 1
        match = re.match(rb"[ \t]*", self.data[start:offset + 200])
        return match.group(0).decode()

    def apply(self):
        data = self.data
        for start, end, text in sorted(self.edits, key=lambda e: (e[0], e[1]), reverse=True):
            data = data[:start] + text.encode("utf-8") + data[end:]
        if b"util/Log.hpp" not in data:
            # after the first #include of the file (never inside an #if: the first one is at the top)
            lines = data.split(b"\n")
            first = next((i for i, l in enumerate(lines) if l.startswith(b"#include")), None)
            if first is not None:
                lines.insert(first + 1, b'#include "util/Log.hpp"')
                data = b"\n".join(lines)
        open(self.path, "wb").write(data)


def result_is_movable(cursor):
    """False for a result of a class that derives from Immovable (directly or through its bases): it cannot be moved into a logging variable."""
    declaration = cursor.result_type.get_canonical().get_declaration()
    seen = set()

    def immovable(decl):
        if decl is None or decl.kind not in (ci.CursorKind.CLASS_DECL, ci.CursorKind.STRUCT_DECL) or decl.hash in seen:
            return False
        seen.add(decl.hash)
        for child in decl.get_children():
            if child.kind == ci.CursorKind.CXX_BASE_SPECIFIER:
                if "Immovable" in child.spelling or immovable(child.type.get_canonical().get_declaration()):
                    return True
        return False

    return not immovable(declaration)


def instrument(cursor, source, counters):
    body = body_of(cursor)
    if body is None or not cursor.is_definition():
        return
    start, end = body.extent.start.offset, body.extent.end.offset
    if source.data[start:start + 1] != b"{" or source.data[end - 1:end] != b"}":
        return  # `= default`, a body made by a macro, or anything else that is not a plain { ... }
    if b"LENS_LOG_BEGIN" in source.data[start:end]:
        return
    is_header = source.path.endswith(".hpp")
    statements = list(body.get_children())
    if is_header and len(statements) <= 1:
        return
    result_type = cursor.result_type.spelling
    if "auto" in result_type:
        return
    tokens = [t.spelling for t in cursor.get_tokens()]
    head = tokens[:tokens.index("{")] if "{" in tokens else tokens
    if "constexpr" in head or "consteval" in head or "operator" in head:
        return
    if cursor.kind == ci.CursorKind.FUNCTION_TEMPLATE and any("..." in t for t in head):
        pass
    name = qualified_name(cursor)
    if not name:
        return
    level = level_for(name)

    # The named parameters, without the packs.
    parameters = []
    for argument in cursor.get_arguments():
        if not argument.spelling:
            continue
        text = source.text(argument.extent.start.offset, argument.extent.end.offset)
        if "..." in text or "..." in argument.type.spelling:
            continue
        parameters.append(argument.spelling)
    is_void = result_type == "void" or cursor.kind in (ci.CursorKind.CONSTRUCTOR, ci.CursorKind.DESTRUCTOR)
    label = '"%s"' % name

    # The body's braces and the indentation of what goes inside.
    close_line = source.data.rfind(b"\n", 0, end - 1) + 1
    close_alone = source.data[close_line:end - 1].strip() == b""
    outer = source.line_indent(end - 1) if close_alone else source.line_indent(start)
    inner = outer + "    "

    returns = find_returns(body, [])
    if any(source.data[r.extent.start.offset:r.extent.start.offset + 6] != b"return" for r in returns):
        return  # a return that a macro writes: it cannot be rewritten here
    movable = result_is_movable(cursor)
    # Returns first: each becomes one statement that logs and returns.
    for ret in returns:
        children = list(ret.get_children())
        r_start, r_end = ret.extent.start.offset, ret.extent.end.offset
        semicolon = source.data.index(b";", r_end)
        if not children:
            source.edits.append((r_start, semicolon + 1, "LENS_RETURN_VOID(%s, %s);" % (level, label)))
            continue
        expr = children[0]
        expr_text = source.text(expr.extent.start.offset, expr.extent.end.offset)
        if is_void:
            source.edits.append((r_start, semicolon + 1, "{ %s; LENS_RETURN_VOID(%s, %s); }" % (expr_text, level, label)))
        elif unwrap(expr).kind in SIMPLE_KINDS or re.fullmatch(r"[A-Za-z_]\w*", expr_text):
            source.edits.append((r_start, semicolon + 1, "{ LENS_LOG_END(%s, %s, %s); return %s; }" % (level, label, expr_text, expr_text)))
        elif not movable:
            # A type that can neither be copied nor moved can only be returned as it is made: the end is logged, without the result.
            source.edits.append((r_start, semicolon + 1, "{ LENS_LOG_END(%s, %s); return %s; }" % (level, label, expr_text)))
        else:
            if expr_text.startswith("{"):
                expr_text = result_type + expr_text
            source.edits.append((r_start, semicolon + 1, "LENS_RETURN(%s, %s, %s);" % (level, label, expr_text)))

    begin = "LENS_LOG_BEGIN(%s, %s%s);" % (level, label, "".join(", " + p for p in parameters))
    if source.data[start:end].strip() in (b"{}", b"{ }"):
        source.edits.append((start, end, "{\n%s%s\n%s%s\n%s}" % (inner, begin, inner, ("LENS_LOG_END(%s, %s);" % (level, label)) if is_void else "", outer)))
    else:
        source.edits.append((start + 1, start + 1, "\n%s%s" % (inner, begin)))
        last = statements[-1] if statements else None
        ends_with_return = last is not None and last.kind == ci.CursorKind.RETURN_STMT
        ends_with_throw = last is not None and "throw" in source.text(last.extent.start.offset, min(last.extent.start.offset + 6, last.extent.end.offset))
        if is_void and not ends_with_return and not ends_with_throw:
            if close_alone:
                source.edits.append((close_line, close_line, "%sLENS_LOG_END(%s, %s);\n" % (inner, level, label)))
            else:
                source.edits.append((end - 1, end - 1, " LENS_LOG_END(%s, %s); " % (level, label)))
    counters[level] = counters.get(level, 0) + 1


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    dry = "--dry-run" in sys.argv
    commands = {os.path.realpath(e["file"]): e for e in json.load(open(os.path.join(ROOT, "build", "compile_commands.json")))}
    files = [os.path.realpath(a) for a in args]
    if not files:
        files = sorted(p for p in commands if p.startswith(INTERNAL + os.sep) and p.endswith((".cpp", ".mm")))
    index = ci.Index.create()
    sources, counters, seen = {}, {}, set()

    for path in files:
        entry = commands[path]
        tu = index.parse(path, args=compile_arguments(entry))
        # Errors in the standard library headers (libclang may be older than the compiler that builds the code) do not matter; errors in our own do.
        errors = [d for d in tu.diagnostics if d.severity >= ci.Diagnostic.Error and d.location.file is not None
                  and os.path.realpath(d.location.file.name).startswith(INTERNAL + os.sep)]
        if errors:
            # Mostly libclang being older than the standard library of this machine. The tree is still there (clang recovers), and the result is
            # checked by compiling: say so, and go on.
            print("note: errors while reading", os.path.relpath(path, ROOT), "line", errors[0].location.line, "-", errors[0].spelling[:90])

        def visit(node):
            location = node.location.file
            if location is not None and not os.path.realpath(location.name).startswith(INTERNAL + os.sep):
                return  # system headers, third-party code and the public headers: nothing of ours to change
            if location is not None and node.kind in FUNCTION_KINDS:
                file_path = os.path.realpath(location.name)
                relative = os.path.relpath(file_path, INTERNAL)
                if file_path.startswith(INTERNAL + os.sep) and relative not in SKIP_FILES:
                    key = (file_path, node.extent.start.offset)
                    if key not in seen and node.is_definition():
                        seen.add(key)
                        source = sources.setdefault(file_path, Source(file_path))
                        instrument(node, source, counters)
            for child in node.get_children():
                visit(child)

        visit(tu.cursor)
        print("read", os.path.relpath(path, ROOT), flush=True)

    print("functions:", counters)
    if not dry:
        for source in sources.values():
            source.apply()
        print("changed", len(sources), "files")


if __name__ == "__main__":
    main()
