# make_traces.py <VIXL> <traces.bin> [<name> ...]: the results that VIXL recorded for each form of an instruction, with the words and the inputs, in one file (traces.hpp has
# its layout). With names (fmla_4S, fcvtzs_xd) only those forms are taken. Only the standard library is used, and VIXL's files are read as text.
#
# Which forms there are, with which inputs, is written in the macros of test/aarch64/test-simulator-aarch64.cc: they are expanded here as a compiler does it. The inputs are in
# test-simulator-inputs-aarch64.h, the results in traces/*.h, 100 MB of them.
import array
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import words  # noqa: E402  (beside this file, which `python -I` does not look at)

NONE = 0xFFFFFFFF
SCALAR, FLAGS, INTEGER, SLIDE, SLIDE_TWO, INSERT = range(6)                      # traces.hpp says what is done for each
TOKEN = re.compile(r'"[^"\n]*"|[A-Za-z_]\w*|\d\w*|##|\S|\s+')


# ---- as much of a preprocessor as these files need
def without_comments(text):
    text = re.sub(r'/\*.*?\*/', ' ', text, flags=re.S)
    return re.sub(r'//[^\n]*', '', text).replace('\\\n', ' ')


def macros_of(text):
    found = {}
    for m in re.finditer(r'^#define[ \t]+(\w+)(\(([^)]*)\))?[ \t]*(.*)$', text, flags=re.M):
        found[m[1]] = (None if m[2] is None else [p.strip() for p in m[3].split(',')], TOKEN.findall(m[4].strip()))
    return found


def trimmed(tokens):
    begin, end = 0, len(tokens)
    while begin < end and tokens[begin].isspace():
        begin += 1
    while end > begin and tokens[end - 1].isspace():
        end -= 1
    return tokens[begin:end]


def arguments(tokens, at):
    """From behind an opening parenthesis: the arguments, and the place behind the closing one."""
    found, now, depth = [], [], 0
    while True:
        t = tokens[at]
        at += 1
        if t in (')', ']', '}'):
            if depth == 0:
                return [trimmed(a) for a in found + [now]], at
            depth -= 1
        if t in ('(', '[', '{'):
            depth += 1
        if t == ',' and depth == 0:
            found.append(now)
            now = []
        else:
            now.append(t)


def filled_in(body, given, macros, off):
    def beside(at, step):
        at += step
        while 0 <= at < len(body) and body[at].isspace():
            at += step
        return body[at] if 0 <= at < len(body) else ''
    out, at = [], 0
    while at < len(body):
        t = body[at]
        if t == '#' and beside(at, 1) in given:
            at = body.index(beside(at, 1), at)
            out.append('"' + ''.join(given[body[at]]) + '"')
        elif t in given:
            out += given[t] if '##' in (beside(at, 1), beside(at, -1)) else expanded(given[t], macros, off)
        else:
            out.append(t)
        at += 1
    return TOKEN.findall(re.sub(r'\s*##\s*', '', ''.join(out)))


def expanded(tokens, macros, off=frozenset()):
    out, at = [], 0
    while at < len(tokens):
        t = tokens[at]
        at += 1
        if t not in macros or t in off:
            out.append(t)
            continue
        parameters, body = macros[t]
        if parameters is None:
            out += expanded(body, macros, off | {t})
            continue
        opening = at
        while opening < len(tokens) and tokens[opening].isspace():
            opening += 1
        if opening >= len(tokens) or tokens[opening] != '(':
            out.append(t)
            continue
        given, at = arguments(tokens, opening + 1)
        out += expanded(filled_in(body, dict(zip(parameters, given)), macros, off), macros, off | {t})
    return out


# ---- VIXL's files
def calls(path):
    """For each test: the function that runs it (Test2OpNEON), and its arguments as text."""
    text = without_comments(open(path, encoding='utf-8').read())
    text = text[text.index('#define STRINGIFY'):]
    flat = ''.join(expanded(TOKEN.findall(re.sub(r'^#.*$', '', text, flags=re.M)), macros_of(text)))
    for body in re.split(r'\bTEST\s*\(', flat)[1:]:
        m = re.search(r'\b(Test\w+)\s*\(', body)
        if m:
            yield m[1], [''.join(a) for a in arguments(TOKEN.findall(body[m.end():]), 0)[0]]


def inputs(path):
    """name -> (bytes of one element, or 0 for the lists of numbers, and the elements)."""
    text = without_comments(open(path, encoding='utf-8').read())
    macros, found = macros_of(text), {}
    size = {'uint8_t': 1, 'uint16_t': 2, 'uint32_t': 4, 'uint64_t': 8, 'int': 0, 'double': 0}
    for m in re.finditer(r'\bconst (\w+) (\w+)\[\]\s*=\s*\{(.*?)\};', re.sub(r'^#.*$', '', text, flags=re.M), flags=re.S):
        elements = ''.join(expanded(TOKEN.findall(m[3]), macros)).split(',')
        number = float if m[1] == 'double' else lambda v: int(v, 0)
        found[m[2]] = size[m[1]], [int(number(v.strip())) for v in elements if v.strip()]
    return found


def integer(text):
    m = re.fullmatch(r'\s*(-?)\s*(?:U?INT\d+_C\()?\s*(-?\w+?)u?\)?\s*(- 1)?\s*', text)
    v = int(m[2], 0)
    return (-v if m[1] else v) - (1 if m[3] else 0)


def recordings(folder):
    """name of the array -> file."""
    found = {}
    for file in sorted(os.listdir(folder)):
        if file.endswith('.h'):
            m = re.search(r'\b(kExpected_\w+)\[\]', open(os.path.join(folder, file), encoding='latin-1').read(4096))
            if m:
                found[m[1]] = os.path.join(folder, file)
    return found


def results(path, name):
    """The recording as bytes, the number of bytes of one value, and the number of results."""
    text = open(path, encoding='latin-1').read()
    m = re.search(r'const u?int(\d+)_t ' + name + r'\[\] = \{(.*?)\};\s*const unsigned kExpectedCount_\w+ = (\d+);', text, flags=re.S)
    width = int(m[1])
    all_bits = (1 << width) - 1
    values = array.array({8: 'B', 16: 'H', 32: 'I', 64: 'Q'}[width], [integer(v) & all_bits for v in m[2].split(',') if v.strip()])
    assert values.itemsize * 8 == width
    if sys.byteorder == 'big':
        values.byteswap()
    return values.tobytes(), width // 8, int(m[3])


# ---- one form
def form_of(function, given, lists):
    """What the driver does (a dictionary of the fields of traces.hpp's Form), or the reason why this processor cannot do it."""
    mnemonic = re.search(r'MacroAssembler::(\w+)', ' '.join(given))[1]
    recording = next(a for a in given if a.startswith('kExpected_'))
    shapes = [a[len('kFormat'):] for a in given if re.fullmatch(r'kFormat\w+', a)]
    named = [a for a in given if re.fullmatch(r'kInput\w+', a)]
    name = recording[len('kExpected_'):].replace('NEON_', '')
    form = {'name': name, 'mnemonic': mnemonic, 'recording': recording, 'd': None, 'n': None, 'm': None, 'start_n': 0, 'start_m': 0, 'window': 16, 'operands': 1, 'copy': 0}
    if not shapes:
        shape = name[len(mnemonic) + 1:]
        why = words.absent(mnemonic, ['h' if 'h' in shape else shape])
        if why:
            return why
        form['n'] = named[0]
        if function in ('Test1Op', 'Test2Op', 'Test3Op'):
            count = int(function[4])
            form.update(kind=SCALAR, operands=count, words=[words.scalar(mnemonic, shape, count)], out=8 if shape in ('d', 'ds') else 4)
        elif function in ('TestCmp', 'TestCmpZero'):
            form.update(kind=FLAGS, operands=1 if shape[1:] else 2, words=[words.scalar(mnemonic, shape, 0)], out=1)
        else:
            wide = 64 if shape[0] == 'x' else 32
            fractions = range(wide + 1) if 'Fixed' in function else [0]
            form.update(kind=INTEGER, words=[words.to_integer(mnemonic, shape, f) for f in fractions], out=wide // 8)
        return form

    why = words.absent(mnemonic, shapes)
    if why:
        return why
    lane = [1 << words.arrangement(s)[1] for s in shapes]
    lanes = [max(1, words.arrangement(s)[0]) for s in shapes]
    count = lambda which: len(lists[which][1])
    form['out'] = words.bits(shapes[0]) // 8
    if function == 'Test1OpNEON':
        form.update(kind=SLIDE, n=named[0], start_n=lane[1] * count(named[0]) - 16, words=[words.one(mnemonic, *shapes)])
    elif function == 'Test1OpAcrossNEON':
        window = words.bits(shapes[1]) // 8
        same = form['out'] in (1, 4)                                             # VIXL uses one register for both sides there
        form.update(kind=SLIDE, n=named[0], start_n=lane[1] * (count(named[0]) - lanes[1]), window=window, copy=int(same), words=[words.across(mnemonic, *shapes, 0 if same else 1)])
    elif function == 'Test2OpImmNEON':
        form.update(kind=SLIDE, n=named[0], start_n=lane[1] * count(named[0]) - 16, words=[words.with_number(mnemonic, *shapes, v) for v in lists[named[1]][1]])
    elif function == 'TestOpImmOpImmNEON':
        source = named[2]
        form.update(kind=INSERT, d=named[0], n=source, start_n=lane[1] * (count(source) - lanes[1]),
                    words=[words.insert(shapes[0], a, b) for a in lists[named[1]][1] for b in lists[named[3]][1]])
    else:
        # The last 16 bytes are taken from the number of elements, as if each were one byte: so they are somewhere in the middle of most lists.
        form.update(kind=SLIDE_TWO, d=named[0], n=named[1], m=named[2], start_n=count(named[1]) - 16, start_m=count(named[2]) - 16, out=16)
        if function == 'Test2OpNEON':
            form['words'] = [words.three(mnemonic, *shapes)]
            form['narrow'] = words.bits(shapes[0]) // 8
        else:
            form['words'] = [words.by_element(mnemonic, *shapes, lane=v) for v in lists[named[3]][1]]
    return form


def steps(form, lists):
    n = len(lists[form['n']][1])
    if form['kind'] in (SCALAR, FLAGS):
        return n ** form['operands']
    return n * (len(lists[form['m']][1]) if form['m'] else 1)


def main(vixl, out, only):
    folder = vixl if os.path.exists(os.path.join(vixl, 'test-simulator-aarch64.cc')) else os.path.join(vixl, 'test', 'aarch64')
    lists = inputs(os.path.join(folder, 'test-simulator-inputs-aarch64.h'))
    recorded, absent, forms = 0, {}, []
    for function, given in calls(os.path.join(folder, 'test-simulator-aarch64.cc')):
        recorded += 1
        form = form_of(function, given, lists)
        if isinstance(form, str):
            absent[form] = absent.get(form, 0) + 1
        elif not only or form['name'] in only:
            forms.append(form)
    missing = set(only) - {f['name'] for f in forms}
    if missing:
        sys.exit('no such form: ' + ' '.join(sorted(missing)))

    text = ''.join('%d of %s\n' % (n, why) for why, n in sorted(absent.items())).encode()
    code, data, places = [], bytearray(text), {}
    used = sorted({f[k] for f in forms for k in 'dnm' if f[k]})
    list_rows = []
    for name in used:
        size, elements = lists[name]
        places[name] = len(list_rows)
        list_rows.append((len(data), size, len(elements)))
        data += b''.join(v.to_bytes(size, 'little') for v in elements)
    rows, files = [], recordings(os.path.join(folder, 'traces'))
    for f in forms:
        got, width, count = results(files[f['recording']], f['recording'])
        each, left = divmod(len(got), steps(f, lists) * len(f['words']))
        if left or each > f['out'] or each == 0:
            sys.exit('%s: %d bytes for %d steps of %d words' % (f['name'], len(got), steps(f, lists), len(f['words'])))
        rows.append(struct.pack('<32s15I', f['name'].encode(), f['kind'], f['operands'], *[places[f[k]] if f[k] else NONE for k in 'dnm'], f['start_n'], f['start_m'], f['window'], f['copy'],
                                len(code), len(f['words']), len(data), each, width, steps(f, lists)))
        code += f['words']
        data += got
    with open(out, 'wb') as file:
        file.write(struct.pack('<8s8I', b'NUEVIXL1', len(list_rows), len(rows), len(code), len(data), recorded, sum(absent.values()), len(text), 0))
        file.write(b''.join(struct.pack('<3I', *r) for r in list_rows))
        file.write(b''.join(rows))
        file.write(struct.pack('<%dI' % len(code), *code))
        file.write(data)
    print('%d forms, %d words, %d results of %d recorded forms; %d are of later processors' % (len(rows), len(code), sum(steps(f, lists) * len(f['words']) for f in forms), recorded, sum(absent.values())))


if __name__ == '__main__':
    if len(sys.argv) < 3:
        sys.exit('usage: make_traces.py <VIXL> <traces.bin> [<name> ...]')
    main(sys.argv[1], sys.argv[2], sys.argv[3:])
