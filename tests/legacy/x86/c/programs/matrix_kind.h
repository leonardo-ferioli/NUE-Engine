// Included once for each kind of number: REAL is the type, KIND() makes a name of its own, ROOT() a square root, PUT() writes one.
typedef struct { REAL m[4][4]; } KIND(Matrix);
typedef struct { REAL x, y, z, w; } KIND(Quaternion);

static APART REAL KIND(any)(Random* r) { return (REAL)((i32)next_random(r) >> 16) / (REAL)4096; }
static APART void KIND(multiply)(KIND(Matrix)* out, const KIND(Matrix)* a, const KIND(Matrix)* b) {
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            REAL v = 0;
            for (int k = 0; k < 4; ++k) v += a->m[i][k] * b->m[k][j];
            out->m[i][j] = v;
        }
}
static APART REAL KIND(determinant)(const KIND(Matrix)* a) {
    const REAL(*m)[4] = a->m;
    const REAL s0 = m[0][0] * m[1][1] - m[1][0] * m[0][1], s1 = m[0][0] * m[1][2] - m[1][0] * m[0][2], s2 = m[0][0] * m[1][3] - m[1][0] * m[0][3];
    const REAL s3 = m[0][1] * m[1][2] - m[1][1] * m[0][2], s4 = m[0][1] * m[1][3] - m[1][1] * m[0][3], s5 = m[0][2] * m[1][3] - m[1][2] * m[0][3];
    const REAL c5 = m[2][2] * m[3][3] - m[3][2] * m[2][3], c4 = m[2][1] * m[3][3] - m[3][1] * m[2][3], c3 = m[2][1] * m[3][2] - m[3][1] * m[2][2];
    const REAL c2 = m[2][0] * m[3][3] - m[3][0] * m[2][3], c1 = m[2][0] * m[3][2] - m[3][0] * m[2][2], c0 = m[2][0] * m[3][1] - m[3][0] * m[2][1];
    return s0 * c5 - s1 * c4 + s2 * c3 + s3 * c2 - s4 * c1 + s5 * c0;
}
static REAL KIND(size_of)(REAL v) { return v < 0 ? -v : v; }
static APART int KIND(invert)(KIND(Matrix)* out, const KIND(Matrix)* in) {              // Gauss and Jordan, with the largest pivot
    KIND(Matrix) a = *in;
    for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) out->m[i][j] = i == j ? (REAL)1 : (REAL)0;
    for (int c = 0; c < 4; ++c) {
        int best = c;
        for (int i = c + 1; i < 4; ++i) if (KIND(size_of)(a.m[i][c]) > KIND(size_of)(a.m[best][c])) best = i;
        if (a.m[best][c] == 0) return 0;
        for (int j = 0; j < 4; ++j) {
            REAL t = a.m[c][j]; a.m[c][j] = a.m[best][j]; a.m[best][j] = t;
            t = out->m[c][j]; out->m[c][j] = out->m[best][j]; out->m[best][j] = t;
        }
        const REAL by = (REAL)1 / a.m[c][c];
        for (int j = 0; j < 4; ++j) { a.m[c][j] *= by; out->m[c][j] *= by; }
        for (int i = 0; i < 4; ++i) {
            if (i == c) continue;
            const REAL f = a.m[i][c];
            for (int j = 0; j < 4; ++j) { a.m[i][j] -= f * a.m[c][j]; out->m[i][j] -= f * out->m[c][j]; }
        }
    }
    return 1;
}
static APART KIND(Quaternion) KIND(turn)(const KIND(Quaternion)* a, const KIND(Quaternion)* b) {       // a structure as the result
    KIND(Quaternion) q;
    q.x = a->w * b->x + a->x * b->w + a->y * b->z - a->z * b->y;
    q.y = a->w * b->y - a->x * b->z + a->y * b->w + a->z * b->x;
    q.z = a->w * b->z + a->x * b->y - a->y * b->x + a->z * b->w;
    q.w = a->w * b->w - a->x * b->x - a->y * b->y - a->z * b->z;
    const REAL size = ROOT(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    q.x /= size; q.y /= size; q.z /= size; q.w /= size;
    return q;
}
static APART void KIND(rotation)(KIND(Matrix)* m, const KIND(Quaternion)* q) {
    const REAL x2 = q->x + q->x, y2 = q->y + q->y, z2 = q->z + q->z;
    const REAL xx = q->x * x2, yy = q->y * y2, zz = q->z * z2, xy = q->x * y2, xz = q->x * z2, yz = q->y * z2, wx = q->w * x2, wy = q->w * y2, wz = q->w * z2;
    const KIND(Matrix) r = {{{1 - (yy + zz), xy + wz, xz - wy, 0}, {xy - wz, 1 - (xx + zz), yz + wx, 0}, {xz + wy, yz - wx, 1 - (xx + yy), 0}, {0, 0, 0, 1}}};
    *m = r;
}
static APART void KIND(put_matrix)(const KIND(Matrix)* m) { for (int i = 0; i < 4; ++i) { for (int j = 0; j < 4; ++j) { PUT(m->m[i][j]); put_char(' '); } put_char('\n'); } }

static APART void KIND(all)(void) {
    Random r = {99};
    KIND(Matrix) a, b, c, d;
    KIND(Quaternion) q = {(REAL)0.5, (REAL)-0.25, (REAL)0.125, 1}, p = {(REAL)0.1, (REAL)0.2, (REAL)0.3, (REAL)0.4};
    for (int n = 0; n < 6; ++n) {
        for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) { a.m[i][j] = KIND(any)(&r); b.m[i][j] = KIND(any)(&r); }
        KIND(multiply)(&c, &a, &b);
        KIND(put_matrix)(&c);
        PUT(KIND(determinant)(&a));
        put_number(KIND(invert)(&d, &a));
        put_char('\n');
        KIND(put_matrix)(&d);
        for (int k = 0; k < 20; ++k) p = KIND(turn)(&q, &p);
        KIND(rotation)(&d, &p);
        KIND(put_matrix)(&d);
    }
}

#undef REAL
#undef KIND
#undef ROOT
#undef PUT
