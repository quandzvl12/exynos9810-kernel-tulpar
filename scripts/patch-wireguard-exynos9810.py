#!/usr/bin/env python3
"""Apply the Exynos9810-specific WireGuard compatibility fix."""
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
COMPAT = ROOT / "net/wireguard/compat/compat.h"
QUEUEING = ROOT / "net/wireguard/queueing.h"
SKBUFF = ROOT / "include/linux/skbuff.h"


def fail(message):
    print("wireguard-exynos9810: ERROR: " + message, file=sys.stderr)
    raise SystemExit(1)


if not COMPAT.is_file() or not QUEUEING.is_file():
    fail("WireGuard source is missing; run scripts/fetch-latest-wireguard.sh first.")

skbuff_text = SKBUFF.read_text(encoding="utf-8")
if not re.search(r"static\s+inline\s+void\s+skb_reset_redirect\s*\(", skbuff_text):
    fail("the Exynos9810 kernel header no longer contains skb_reset_redirect(); review this patch.")

compat_lines = COMPAT.read_text(encoding="utf-8").splitlines(keepends=True)
redirect_defs = [
    i for i, line in enumerate(compat_lines)
    if re.search(r"static\s+inline\s+void\s+skb_reset_redirect\s*\(", line)
]
if len(redirect_defs) > 1:
    fail("found multiple WireGuard skb_reset_redirect() fallback definitions.")

compat_changed = False
if redirect_defs:
    fn_line = redirect_defs[0]
    guard_line = None
    for i in range(fn_line - 1, -1, -1):
        if re.match(r"^\s*#\s*(if|ifdef|ifndef)\b", compat_lines[i]):
            guard_line = i
            break
    if guard_line is None:
        fail("could not locate the preprocessor guard for skb_reset_redirect().")

    opening = compat_lines[guard_line]
    match = re.match(r"^(\s*#\s*if\s+)(.*?)(\r?\n)?$", opening)
    if not match:
        fail("skb_reset_redirect() fallback is not protected by a normal #if expression.")

    expression = match.group(2).strip()
    if "CONFIG_SOC_EXYNOS9810" not in expression:
        newline = match.group(3) or "\n"
        compat_lines[guard_line] = (
            match.group(1)
            + "(" + expression + ") && !defined(CONFIG_SOC_EXYNOS9810)"
            + newline
        )
        COMPAT.write_text("".join(compat_lines), encoding="utf-8")
        compat_changed = True
    elif "!defined(CONFIG_SOC_EXYNOS9810)" not in expression:
        fail("unexpected CONFIG_SOC_EXYNOS9810 guard already exists in compat.h.")

compat_text = COMPAT.read_text(encoding="utf-8")
if "static inline void skb_reset_tc(struct sk_buff *skb)" not in compat_text:
    fail("WireGuard compat.h does not provide skb_reset_tc() for the Linux 4.9 target.")

queue_text = QUEUEING.read_text(encoding="utf-8")
function_match = re.search(
    r"static\s+inline\s+void\s+wg_reset_packet\s*\([^)]*\)\s*\{",
    queue_text,
)
if not function_match:
    fail("could not locate wg_reset_packet() in queueing.h.")

body_start = function_match.start()
brace_start = queue_text.find("{", function_match.start())
depth = 0
body_end = None
for pos in range(brace_start, len(queue_text)):
    if queue_text[pos] == "{":
        depth += 1
    elif queue_text[pos] == "}":
        depth -= 1
        if depth == 0:
            body_end = pos + 1
            break
if body_end is None:
    fail("could not determine wg_reset_packet() function boundary.")

body = queue_text[body_start:body_end]
call_pos = body.find("skb_reset_redirect(skb);")
if call_pos < 0:
    fail("wg_reset_packet() does not call skb_reset_redirect().")

queue_changed = False
if "skb_reset_tc(skb);" not in body:
    body_lines = body.splitlines(keepends=True)
    call_line = next(
        i for i, line in enumerate(body_lines)
        if "skb_reset_redirect(skb);" in line
    )
    tc_index_line = next(
        (i for i in range(call_line - 1, -1, -1) if "skb->tc_index = 0;" in body_lines[i]),
        None,
    )
    if tc_index_line is not None:
        endif_line = next(
            (i for i in range(tc_index_line + 1, call_line)
             if body_lines[i].strip() == "#endif"),
            None,
        )
        if endif_line is None:
            fail("tc_index reset has no matching CONFIG_NET_SCHED #endif.")
        indent = re.match(r"^\s*", body_lines[tc_index_line]).group(0)
        body_lines.insert(endif_line, indent + "skb_reset_tc(skb);\n")
    else:
        indent = re.match(r"^\s*", body_lines[call_line]).group(0)
        body_lines[call_line:call_line] = [
            indent + "#ifdef CONFIG_NET_SCHED\n",
            indent + "\tskb_reset_tc(skb);\n",
            indent + "#endif\n",
        ]
    new_body = "".join(body_lines)
    queue_text = queue_text[:body_start] + new_body + queue_text[body_end:]
    QUEUEING.write_text(queue_text, encoding="utf-8")
    queue_changed = True

# Read-back validation.
compat_text = COMPAT.read_text(encoding="utf-8")
redirect_defs = [
    i for i, line in enumerate(compat_text.splitlines())
    if re.search(r"static\s+inline\s+void\s+skb_reset_redirect\s*\(", line)
]
if redirect_defs:
    lines = compat_text.splitlines()
    guard = next(
        (lines[i] for i in range(redirect_defs[0] - 1, -1, -1)
         if re.match(r"^\s*#\s*if\b", lines[i])),
        "",
    )
    if "!defined(CONFIG_SOC_EXYNOS9810)" not in guard:
        fail("WireGuard fallback still lacks the Exynos9810 exclusion.")

queue_text = QUEUEING.read_text(encoding="utf-8")
start = queue_text.find("static inline void wg_reset_packet")
brace = queue_text.find("{", start)
depth = 0
for pos in range(brace, len(queue_text)):
    if queue_text[pos] == "{":
        depth += 1
    elif queue_text[pos] == "}":
        depth -= 1
        if depth == 0:
            final_body = queue_text[start:pos + 1]
            break
else:
    fail("final wg_reset_packet() validation failed.")
if "skb_reset_tc(skb);" not in final_body:
    fail("wg_reset_packet() still lacks skb_reset_tc().")

print(
    "wireguard-exynos9810: compatibility validated "
    + "(fallback guard " + ("updated" if compat_changed else "already correct")
    + "; traffic-control reset " + ("added" if queue_changed else "already present") + ")."
)
