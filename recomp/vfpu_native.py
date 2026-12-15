"""Native C for common VFPU instructions (instead of a call into the runtime/vfpu.c interpreter).

Operand registers are resolved here, at translation time, so the generated code reads and writes c->v[]
directly. Only the forms the interpreter treats without prefixes are translated: an instruction right after
a vpfxs/vpfxt/vpfxd keeps the interpreter call, which applies and then clears the prefixes. With no prefix
pending the interpreter's prefix steps do nothing, so the result is the same.

Every translated instruction is wrapped in VN_BEGIN/VN_END. A build with -DVFPU_VERIFY runs the interpreter on
the same input after the native code and logs any difference (runtime/vfpu.c, vfpu_verify_*).
"""


def vsize(op):
    return (((op >> 7) & 1) | (((op >> 15) & 1) << 1)) + 1


def vec_regs(n, reg):
    mtx, col, tr = (reg >> 2) & 7, reg & 3, (reg >> 5) & 1
    if n == 1:
        tr, row = 0, (reg >> 5) & 3
    elif n == 3:
        row = (reg >> 6) & 1
    else:
        row = (reg >> 5) & 2
    return [mtx * 4 + ((((row + i) & 3) + col * 32) if tr else (col + ((row + i) & 3) * 32)) for i in range(n)]


def mtx_regs(n, reg):
    """out[j*4+i]: column j, row i (same layout as mtx_regs_calc in runtime/vfpu.c)."""
    mtx, col, tr = (reg >> 2) & 7, reg & 3, (reg >> 5) & 1
    if n == 1:
        tr, row = 0, (reg >> 5) & 3
    elif n == 3:
        row = (reg >> 6) & 1
    else:
        row = (reg >> 5) & 2
    out = [None] * 16
    for i in range(n):
        for j in range(n):
            out[j * 4 + i] = mtx * 4 + ((((row + i) & 3) + ((col + j) & 3) * 32) if tr
                                        else (((col + j) & 3) + ((row + i) & 3) * 32))
    return out


def VD(op): return op & 0x7F
def VS(op): return (op >> 8) & 0x7F
def VT(op): return (op >> 16) & 0x7F


def F(k): return f"c->v[{k}].f"
def U(k): return f"c->v[{k}].u"


def is_prefix(raw):
    return raw is not None and (raw >> 26) == 0x37 and ((raw >> 23) & 7) < 6


def _consumes_prefixes(raw):
    """A VFPU operation (not a load, store or transfer): it applies and clears pending prefixes."""
    top = raw >> 26
    return top in (0x18, 0x19, 0x1B, 0x34, 0x3C) or (top == 0x37 and ((raw >> 23) & 7) >= 6)


def prefix_pending(prev_raws):
    """prev_raws: the raw words before the instruction, nearest first (None where unknown)."""
    for r in prev_raws:
        if r is None:
            return False
        if is_prefix(r):
            return True
        if _consumes_prefixes(r):
            return False
    return False


def _wrap(addr, raw, code):
    return f"{{ VN_BEGIN({addr:#010x}u, {raw:#010x}u) {code} VN_END({addr:#010x}u, {raw:#010x}u) }}"


def _vec_out(d_regs, exprs):
    """Compute every result into locals first (sources and destination may overlap), then store."""
    tmp = " ".join(f"const float d{i} = {e};" for i, e in enumerate(exprs))
    st = " ".join(f"{F(r)} = d{i};" for i, r in enumerate(d_regs))
    return f"{tmp} {st}"


def _load_vec(prefix, regs):
    return " ".join(f"const float {prefix}{i} = {F(r)};" for i, r in enumerate(regs))


def native(addr, raw, prev_raws, base_expr):
    """C for the instruction, or None to keep the interpreter call. base_expr(rs) gives the GPR expression."""
    op = raw
    top = op >> 26
    if top in (0x32, 0x3A):  # lv.s / sv.s
        rs, off = (op >> 21) & 31, ((op & 0xFFFC) ^ 0x8000) - 0x8000
        k = ((op >> 16) & 0x1F) | ((op & 3) << 5)
        a = f"{base_expr(rs)} + {off & 0xFFFFFFFF:#x}u"
        code = f"{U(k)} = mem_r32({a});" if top == 0x32 else f"mem_w32({a}, {U(k)});"
        return _wrap(addr, raw, code)
    if top in (0x36, 0x3E):  # lv.q / sv.q
        rs, off = (op >> 21) & 31, ((op & 0xFFFC) ^ 0x8000) - 0x8000
        vt = ((op >> 16) & 0x1F) | ((op & 1) << 5)
        r = vec_regs(4, vt)
        a = f"const uint32_t a_ = {base_expr(rs)} + {off & 0xFFFFFFFF:#x}u;"
        if top == 0x36:
            body = " ".join(f"{U(r[i])} = mem_r32(a_ + {4 * i}u);" for i in range(4))
        else:
            body = " ".join(f"mem_w32(a_ + {4 * i}u, {U(r[i])});" for i in range(4))
        return _wrap(addr, raw, f"{a} {body}")
    if top == 0x12:  # mfv / mtv (mfvc/mtvc stay in the interpreter)
        imm, rt, kind = op & 0xFF, (op >> 16) & 31, (op >> 21) & 31
        if imm >= 128:
            return None
        if kind == 3:
            return _wrap(addr, raw, f"c->r[{rt}] = {U(imm)};" if rt else ";")
        if kind == 7:
            return _wrap(addr, raw, f"{U(imm)} = c->r[{rt}];")
        return None

    if prefix_pending(prev_raws):
        return None
    n = vsize(op)

    if top == 0x18:  # vadd / vsub / vdiv
        sub = (op >> 23) & 7
        if sub not in (0, 1, 7):
            return None
        sym = {0: "+", 1: "-", 7: "/"}[sub]
        s, t, d = vec_regs(n, VS(op)), vec_regs(n, VT(op)), vec_regs(n, VD(op))
        code = f"{_load_vec('s', s)} {_load_vec('t', t)} " + _vec_out(d, [f"s{i} {sym} t{i}" for i in range(n)])
        return _wrap(addr, raw, code)
    if top == 0x19:
        sub = (op >> 23) & 7
        s, d = vec_regs(n, VS(op)), vec_regs(n, VD(op))
        if sub == 0:  # vmul
            t = vec_regs(n, VT(op))
            code = f"{_load_vec('s', s)} {_load_vec('t', t)} " + _vec_out(d, [f"s{i} * t{i}" for i in range(n)])
            return _wrap(addr, raw, code)
        if sub == 1:  # vdot: sum = 0; sum += s[i]*t[i], in order (as the interpreter)
            t = vec_regs(n, VT(op))
            acc = " ".join(f"sum_ += s{i} * t{i};" for i in range(n))
            code = (f"{_load_vec('s', s)} {_load_vec('t', t)} float sum_ = 0.f; {acc} "
                    f"{F(vec_regs(1, VD(op))[0])} = sum_;")
            return _wrap(addr, raw, code)
        if sub == 2:  # vscl
            k = vec_regs(1, VT(op))[0]
            code = f"{_load_vec('s', s)} const float k_ = {F(k)}; " + _vec_out(d, [f"s{i} * k_" for i in range(n)])
            return _wrap(addr, raw, code)
        return None
    if top == 0x1B:
        sub = (op >> 23) & 7
        if sub not in (2, 3):
            return None
        fn = "fminf" if sub == 2 else "fmaxf"
        s, t, d = vec_regs(n, VS(op)), vec_regs(n, VT(op)), vec_regs(n, VD(op))
        code = f"{_load_vec('s', s)} {_load_vec('t', t)} " + _vec_out(d, [f"{fn}(s{i}, t{i})" for i in range(n)])
        return _wrap(addr, raw, code)
    if top == 0x34 and ((op >> 21) & 31) == 0:
        fn = (op >> 16) & 31
        d = vec_regs(n, VD(op))
        if fn == 3:  # vidt
            lane = VD(op) & (3 if n >= 3 else 1)
            return _wrap(addr, raw, _vec_out(d, ["1.f" if i == lane else "0.f" for i in range(n)]))
        if fn in (6, 7):  # vzero / vone
            v = "1.f" if fn == 7 else "0.f"
            return _wrap(addr, raw, _vec_out(d, [v] * n))
        ops = {0: "s{i}", 1: "fabsf(s{i})", 2: "-s{i}", 16: "1.f / s{i}", 17: "1.f / sqrtf(s{i})",
               22: "sqrtf(fabsf(s{i}))"}
        if fn not in ops:
            return None
        s = vec_regs(n, VS(op))
        return _wrap(addr, raw, f"{_load_vec('s', s)} " + _vec_out(d, [ops[fn].format(i=i) for i in range(n)]))
    if top == 0x3C:
        sub = (op >> 21) & 31
        if sub < 4:  # vmmul: d[a][b] = sum_k s[b][k] * t[a][k]
            S, T, D = mtx_regs(n, VS(op)), mtx_regs(n, VT(op)), mtx_regs(n, VD(op))
            ld = " ".join(f"const float s{j}_{i} = {F(S[j * 4 + i])}; const float t{j}_{i} = {F(T[j * 4 + i])};"
                          for j in range(n) for i in range(n))
            calc = []
            for a in range(n):
                for b in range(n):
                    acc = " ".join(f"m_ += s{b}_{k} * t{a}_{k};" for k in range(n))
                    calc.append(f"float d{a}_{b}; {{ float m_ = 0.f; {acc} d{a}_{b} = m_; }}")
            st = " ".join(f"{F(D[a * 4 + b])} = d{a}_{b};" for a in range(n) for b in range(n))
            return _wrap(addr, raw, f"{ld} {' '.join(calc)} {st}")
        if sub < 16:  # vtfm2/3/4, vhtfm2/3/4
            m = ((op >> 23) & 3) + 1
            S = mtx_regs(m, VS(op))
            v = vec_regs(n, VT(op))
            vals = [F(v[k]) if k < n else ("1.f" if k == n else "0.f") for k in range(m)]
            ld = " ".join(f"const float s{j}_{i} = {F(S[j * 4 + i])};" for j in range(m) for i in range(m))
            ldv = " ".join(f"const float v{k} = {vals[k]};" for k in range(m))
            exprs = []
            for i in range(m):
                acc = " ".join(f"m_ += s{i}_{k} * v{k};" for k in range(m))
                exprs.append(f"({{ float m_ = 0.f; {acc} m_; }})")
            return _wrap(addr, raw, f"{ld} {ldv} " + _vec_out(vec_regs(m, VD(op)), exprs))
        if sub < 20:  # vmscl
            k = vec_regs(1, VT(op))[0]
            S, D = mtx_regs(n, VS(op)), mtx_regs(n, VD(op))
            idx = [j * 4 + i for j in range(n) for i in range(n)]
            ld = " ".join(f"const float s{x} = {F(S[x])};" for x in idx)
            st = " ".join(f"{F(D[x])} = s{x} * k_;" for x in idx)
            return _wrap(addr, raw, f"const float k_ = {F(k)}; {ld} {st}")
        if sub == 28:
            fn = (op >> 16) & 15
            D = mtx_regs(n, VD(op))
            idx = [j * 4 + i for j in range(n) for i in range(n)]
            if fn == 0:  # vmmov
                S = mtx_regs(n, VS(op))
                ld = " ".join(f"const float s{x} = {F(S[x])};" for x in idx)
                st = " ".join(f"{F(D[x])} = s{x};" for x in idx)
                return _wrap(addr, raw, f"{ld} {st}")
            if fn in (3, 6, 7):  # vmidt / vmzero / vmone
                def val(x):
                    j, i = divmod(x, 4)
                    return ("1.f" if i == j else "0.f") if fn == 3 else ("1.f" if fn == 7 else "0.f")
                return _wrap(addr, raw, " ".join(f"{F(D[x])} = {val(x)};" for x in idx))
        return None
    return None
