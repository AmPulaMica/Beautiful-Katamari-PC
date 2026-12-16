#!/usr/bin/env python3
"""Preserve the tested Beautiful Katamari guest CTR dispatch correction."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import sys

FUNCTION = b'DEFINE_REX_FUNC(sub_822AC470)'
BODY = re.compile(rb'^DEFINE_REX_FUNC\(sub_822AC470\)\s*\{.*?^\}', re.M | re.S)


def dispatch_pattern(subject, first, second):
    return re.compile(
        rb'switch\s*\(\s*ctx\.' + subject + rb'\.u32\s*\)\s*\{\s*'
        rb'case\s+' + first + rb'\s*:\s*REX_MUSTTAIL\s+return\s+sub_822AC4F8\(ctx,\s*base\);\s*'
        rb'case\s+' + second + rb'\s*:\s*REX_MUSTTAIL\s+return\s+sub_822AC5A8\(ctx,\s*base\);\s*'
        rb'default\s*:\s*__builtin_trap\(\);')


OLD = dispatch_pattern(b'r10', b'0', b'1')
FIXED = dispatch_pattern(b'ctr', b'0x822AC4F8', b'0x822AC5A8')


def patch(root):
    matches = []
    for path in sorted((root / 'generated' / 'default').glob('beautiful_katamari_recomp.*.cpp')):
        data = path.read_bytes()
        if FUNCTION in data:
            matches.extend((path, data, m) for m in BODY.finditer(data))
    if len(matches) != 1:
        raise RuntimeError(f'Expected exactly one definition of sub_822AC470; found {len(matches)}')
    path, data, match = matches[0]
    body = match.group()
    if FIXED.search(body):
        print(f'Already patched: {path.name} (sub_822AC470)')
        return
    if not OLD.search(body) or b'ctx.ctr.u64 = ctx.r11.u64;' not in body:
        raise RuntimeError('Unexpected generated dispatch; refusing to modify it. Inspect the function manually.')
    new_body = body.replace(b'switch (ctx.r10.u32)', b'switch (ctx.ctr.u32)', 1)
    new_body = new_body.replace(b'case 0:', b'case 0x822AC4F8:', 1)
    new_body = new_body.replace(b'case 1:', b'case 0x822AC5A8:', 1)
    if not FIXED.search(new_body) or new_body == body:
        raise RuntimeError('Patch validation failed; no files modified.')
    path.write_bytes(data[:match.start()] + new_body + data[match.end():])
    print(f'Patched: {path.name} (sub_822AC470, dispatch by CTR)')



# BK_MAP_TIMING_V1 - reapply after each SDK generation, along with DLC dispatch.
MAP_HELPER = r"""// BK_MAP_LIMIT_V1
#include <chrono>
#include <cstdlib>
#include <thread>
namespace {
void bkPaceWorldMap() {
    static const bool enabled = [] {
        const char* value = std::getenv("BK_WORLD_PACE");
        return !(value && value[0] == '0' && value[1] == '\0');
    }();
    if (!enabled) return;
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono;
    constexpr auto period = duration_cast<Clock::duration>(duration<double>(1.0 / 60.0));
    constexpr auto guard = microseconds(1000);
    static thread_local Clock::time_point deadline{};
    auto now = Clock::now();
    if (deadline == Clock::time_point{} || now > deadline + guard) {
        deadline = now + period;
        return;
    }
    if (now + guard < deadline) std::this_thread::sleep_until(deadline - guard);
    while ((now = Clock::now()) < deadline) std::this_thread::yield();
    // Discard missed intervals after stalls or a scene change.
    deadline = (now > deadline + guard ? now : deadline) + period;
}
} // namespace
// BK_MAP_LIMIT_V1_END
"""
MAP_ENTRY = 'DEFINE_REX_FUNC(sub_82307248) {\n\tREX_FUNC_PROLOGUE();\n'
MAP_CALL = '\tif (ctx.lr == 0x8241EF48u && ctx.r30.u32 == 0x8313E8E0u) bkPaceWorldMap();\n'
TICK_BRANCH = '\tif (!ctx.cr6.lt) goto loc_82231E28;\n'
TICK_STEP = """	// BK_VARIABLE_STEP: keep positive sub-minimum deltas in variable-time mode.
	{
		const auto bk_main = REX_LOAD_U32(0x8313E468u);
		if (bk_main && !REX_LOAD_U8(bk_main + 3457u) && ctx.r10.u32 > 0)
			goto loc_82231E28;
	}
"""

def timing_plan(root):
    """Validate both functions before writing either one."""
    plans = []
    for fn in ('82231D48', '82307248'):
        pattern = re.compile(r'^DEFINE_REX_FUNC\(sub_' + fn + r'\)\s*\{.*?^\}', re.M|re.S)
        found = []
        for p in (root / 'generated/default').glob('beautiful_katamari_recomp.*.cpp'):
            raw = p.read_bytes()
            if ('DEFINE_REX_FUNC(sub_' + fn + ')').encode() not in raw:
                continue
            nl = '\r\n' if b'\r\n' in raw else '\n'
            s = raw.decode('utf-8').replace('\r\n', '\n')
            if s.replace('\n',nl).encode() != raw:
                raise RuntimeError(f'Mixed line endings in {p}')
            for match in pattern.finditer(s):
                found.append((p, raw, nl, s, match))
        if len(found) != 1:
            raise RuntimeError(f'Expected one sub_{fn}, found {len(found)}')
        p, raw, nl, s, m = found[0]
        body = m.group()
        if 'BK_TICK_EXPERIMENT' in s or 'BK_WORLD_PACE_V1' in s:
            raise RuntimeError('Remove test instrumentation with the timing installer first.')
        if fn == '82231D48':
            if (body.count(TICK_BRANCH) != 1 or
                'ctx.cr6.Compare<u32>(ctx.r10.u32, 32768, ctx.xer);' not in body or
                'loc_82231E28:' not in body or 'ctx.r11.u32 + 3457' not in body):
                raise RuntimeError('Unexpected tick function. Check the generated source.')
            if TICK_BRANCH + TICK_STEP not in body:
                if 'BK_VARIABLE_STEP' in s:
                    raise RuntimeError('Modified tick fix.')
                s = s[:m.start()] + body.replace(TICK_BRANCH,TICK_BRANCH+TICK_STEP) + s[m.end():]
        else:
            if body.count(MAP_ENTRY)!=1 or 'sub_82309A78(ctx, base);' not in body:
                raise RuntimeError('Unexpected map function. Check the generated source.')
            if not (s.startswith(MAP_HELPER) and MAP_ENTRY+MAP_CALL in body):
                if 'bkPaceWorldMap' in s or 'BK_MAP_LIMIT_V1' in s:
                    raise RuntimeError('Modified world pacing fix.')
                s = MAP_HELPER + s[:m.start()] + body.replace(MAP_ENTRY,MAP_ENTRY+MAP_CALL) + s[m.end():]
        new = s.replace('\n',nl).encode()
        if new != raw:
            plans.append((p,new))
    if len({p for p,_ in plans}) != len(plans):
        raise RuntimeError('Both timing functions now share a file. Review the SDK output.')
    return plans


def apply_timing(root):
    plans = timing_plan(root) + ceiling_plan(root)
    if len({p for p, _ in plans}) != len(plans):
        raise RuntimeError('Timing hook locations have changed. Check generated sources.')
    for path, data in plans:
        path.write_bytes(data)
        print(f'Applied timing correction in {path.name}')


# BK_FPS_CEILING_V2. Keep this independent of SDK config layers, F8 and VSync.
# Each hook has its own clock. Wait only for the remainder of an interval.
CEILING_CPP = r"""// BK_FPS_CEILING_V2
#include <chrono>
#include <mutex>
#include <thread>
namespace {
void BK_GATE() {
    using Clock = std::chrono::steady_clock;
    constexpr auto interval = std::chrono::ceil<Clock::duration>(
        std::chrono::duration<int, std::ratio<1, 120>>{1});
    constexpr auto guard = std::chrono::microseconds(1000);
    static std::mutex gate;
    static Clock::time_point due{};
    const std::lock_guard<std::mutex> lock(gate);
    auto now = Clock::now();
    if (due != Clock::time_point{} && now < due) {
        if (now + guard < due) std::this_thread::sleep_until(due - guard);
        while ((now = Clock::now()) < due) std::this_thread::yield();
    }
    // Advance on the 120 Hz timeline. Do not accumulate wake-up delays.
    // Drop missed time after a stall, scene switch or slower frame rate.
    if (due == Clock::time_point{} || now > due + guard) due = now;
    due += interval;
}
}  // namespace
"""
GATES = {
    '8241D230': ('bkLimitGameUpdates', 'loc_8241D290:\n',
                 '\t// mr r3,r31\n\tctx.r3.u64 = ctx.r31.u64;\n\t// bl 0x824a4ee0\n'),
    '824E8E90': ('bkLimitGameSwaps', '\tctx.lr = 0x824E90E0;\n',
                 '\t__imp__VdSwap(ctx, base);\n')
}

def ceiling_plan(root):
    changes = []
    for fn, (gate, start, end) in GATES.items():
        prefix = CEILING_CPP.replace('BK_GATE', gate)
        call = '\t' + gate + '();\n'
        candidates = []
        for p in (root / 'generated/default').glob('beautiful_katamari_recomp.*.cpp'):
            data = p.read_bytes()
            if ('DEFINE_REX_FUNC(sub_' + fn + ')').encode() not in data:
                continue
            nl = '\r\n' if b'\r\n' in data else '\n'
            s = data.decode('utf-8').replace('\r\n','\n')
            if s.replace('\n',nl).encode()!=data:
                raise RuntimeError(f'Mixed line endings in {p}')
            for match in re.finditer(r'^DEFINE_REX_FUNC\(sub_' + fn + r'\)\s*\{.*?^\}', s, re.M | re.S):
                candidates.append((p,nl,s,match))
        if len(candidates)!=1:
            raise RuntimeError(f'Expected one sub_{fn}, found {len(candidates)}')
        p,nl,s,match = candidates[0]
        body = match.group()
        if s.startswith(prefix) and body.count(start+call+end)==1 and s.count(gate)==2:
            continue
        if gate in s or 'BK_FPS_CEILING_' in s or body.count(start+end)!=1:
            raise RuntimeError(f'Unexpected FPS hook site in {p}')
        updated = prefix + s[:match.start()] + body.replace(start+end,start+call+end) + s[match.end():]
        changes.append((p,updated.replace('\n',nl).encode()))
    return changes

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--regenerate', action='store_true', help='Run ReXGlue codegen first, using REX_CLI.')
    parser.add_argument('--root', type=Path, default=Path.cwd(), help='Project root (default: current directory).')
    args = parser.parse_args()
    root = args.root.resolve()
    try:
        if args.regenerate:
            cli = os.environ.get('REX_CLI')
            if not cli:
                raise RuntimeError('Set REX_CLI to the ReXGlue SDK executable first.')
            subprocess.run([cli, 'codegen', 'beautiful_katamari_manifest.toml', '--ignore-stamp'], cwd=root, check=True)
        patch(root)
        apply_timing(root)
    except (OSError, RuntimeError, subprocess.CalledProcessError) as exc:
        print(f'ERROR: {exc}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
