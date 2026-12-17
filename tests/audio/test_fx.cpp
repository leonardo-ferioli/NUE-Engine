// Effects and tools: time stretch / pitch, engine sound, recorded sweep player, haptics, latency tracker.
#include "nue_test.h"

#include "nue/audio_fx.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

static const double kPi = 3.14159265358979323846;

static std::vector<float> sine(double f, double rate, size_t n, double amp = 0.5) {
    std::vector<float> v(n);
    for (size_t i = 0; i < n; ++i) v[i] = float(amp * std::sin(2.0 * kPi * f * double(i) / rate));
    return v;
}

// Amplitude of the component at `f` (least squares sine fit over the range).
static double amp_at(const float* x, size_t n, double f, double rate) {
    double cc = 0, ss = 0, cs = 0, yc = 0, ys = 0;
    for (size_t i = 0; i < n; ++i) {
        const double w = 2.0 * kPi * f * double(i) / rate, c = std::cos(w), s = std::sin(w);
        cc += c * c; ss += s * s; cs += c * s; yc += x[i] * c; ys += x[i] * s;
    }
    const double det = cc * ss - cs * cs;
    const double a = (yc * ss - ys * cs) / det, b = (ys * cc - yc * cs) / det;
    return std::sqrt(a * a + b * b);
}

// Frequency with the most energy in [lo, hi] (coarse scan then the fit is good enough for tones).
static double dominant(const float* x, size_t n, double rate, double lo, double hi, double step = 1.0) {
    double best = 0, bf = lo;
    for (double f = lo; f <= hi; f += step) {
        const double a = amp_at(x, n, f, rate);
        if (a > best) { best = a; bf = f; }
    }
    return bf;
}

TEST_CASE(stretch_changes_speed_and_pitch_independently) {
    const double rate = 48000;
    auto in = sine(440.0, rate, 48000);
    // twice as slow: twice as many frames, the same pitch
    std::vector<float> slow(96000 + 16);
    CHECK_EQ(nue_stretch_buffer(in.data(), 48000, 1, 48000, 0.5f, 0.0f, slow.data(), uint32_t(slow.size())), 96000u);
    CHECK_NEAR(dominant(&slow[20000], 40000, rate, 400, 480), 440.0, 2.0);
    CHECK_NEAR(amp_at(&slow[20000], 40000, 440.0, rate), 0.5, 0.06);
    // twice as fast
    std::vector<float> fast(24000 + 16);
    CHECK_EQ(nue_stretch_buffer(in.data(), 48000, 1, 48000, 2.0f, 0.0f, fast.data(), uint32_t(fast.size())), 24000u);
    CHECK_NEAR(dominant(&fast[6000], 12000, rate, 400, 480), 440.0, 3.0);
    // same speed, one octave up
    std::vector<float> up(48000 + 16);
    CHECK_EQ(nue_stretch_buffer(in.data(), 48000, 1, 48000, 1.0f, 12.0f, up.data(), uint32_t(up.size())), 48000u);
    CHECK_NEAR(dominant(&up[10000], 24000, rate, 800, 960), 880.0, 4.0);
    CHECK(amp_at(&up[10000], 24000, 440.0, rate) < 0.1);
    // a fifth down
    std::vector<float> down(48000 + 16);
    CHECK_EQ(nue_stretch_buffer(in.data(), 48000, 1, 48000, 1.0f, -7.0f, down.data(), uint32_t(down.size())), 48000u);
    CHECK_NEAR(dominant(&down[10000], 24000, rate, 240, 340), 440.0 * std::pow(2.0, -7.0 / 12.0), 3.0);
    // the result is time aligned: the sound starts right away and is as long as asked
    double head = 0;
    for (size_t i = 0; i < 2000; ++i) head = std::max(head, double(std::fabs(up[i])));
    CHECK(head > 0.1);
    // deterministic
    std::vector<float> again(48000 + 16);
    nue_stretch_buffer(in.data(), 48000, 1, 48000, 1.0f, 12.0f, again.data(), uint32_t(again.size()));
    CHECK(std::memcmp(up.data(), again.data(), 48000 * sizeof(float)) == 0);
}

TEST_CASE(stretch_streams_in_blocks_and_keeps_channels_apart) {
    nue_stretch s = nullptr;
    CHECK_EQ(nue_stretch_create(2, 44100, 0, 1024, &s), NUE_OK);
    CHECK(nue_stretch_input_latency(s) > 100);
    CHECK(nue_stretch_output_latency(s) > 100);
    CHECK_EQ(nue_stretch_set_pitch_semitones(s, 3.0f), NUE_OK);
    CHECK_EQ(nue_stretch_set_pitch_semitones(s, 99.0f), NUE_ERR_INVALID_ARGUMENT);
    std::vector<float> in(size_t(441) * 2), out;
    size_t t = 0;
    for (int blk = 0; blk < 150; ++blk) {                      // 1.5 s, in blocks of 10 ms, left 300 Hz, right silent
        for (size_t i = 0; i < 441; ++i) { in[i * 2] = float(0.4 * std::sin(2.0 * kPi * 300.0 * double(t + i) / 44100.0)); in[i * 2 + 1] = 0.0f; }
        t += 441;
        std::vector<float> blkout(size_t(441) * 2);
        CHECK_EQ(nue_stretch_process(s, in.data(), 441, blkout.data(), 441), NUE_OK);
        out.insert(out.end(), blkout.begin(), blkout.end());
    }
    std::vector<float> left, right;
    for (size_t i = 22050; i < out.size() / 2; ++i) { left.push_back(out[i * 2]); right.push_back(out[i * 2 + 1]); }
    const double target = 300.0 * std::pow(2.0, 3.0 / 12.0);
    CHECK_NEAR(dominant(left.data(), left.size(), 44100, target - 20, target + 20), target, 2.0);
    double rmax = 0;
    for (float v : right) rmax = std::max(rmax, double(std::fabs(v)));
    CHECK(rmax < 1e-3);                                        // the silent channel stays silent
    // flush returns the tail
    std::vector<float> tail(size_t(2048) * 2);
    CHECK_EQ(nue_stretch_flush(s, tail.data(), 2048), NUE_OK);
    nue_stretch_reset(s);
    nue_stretch_destroy(s);
    CHECK_EQ(nue_stretch_create(0, 44100, 0, 0, &s), NUE_ERR_INVALID_ARGUMENT);
    // the cheaper preset has less latency
    nue_stretch c = nullptr, n = nullptr;
    CHECK_EQ(nue_stretch_create(1, 48000, NUE_STRETCH_CHEAPER, 0, &c), NUE_OK);
    CHECK_EQ(nue_stretch_create(1, 48000, 0, 0, &n), NUE_OK);
    CHECK(nue_stretch_output_latency(c) + nue_stretch_input_latency(c) < nue_stretch_output_latency(n) + nue_stretch_input_latency(n));
    nue_stretch_destroy(c); nue_stretch_destroy(n);
}

TEST_CASE(engine_synth_follows_rpm_and_load) {
    nue_engine_synth_desc d;
    nue_engine_synth_desc_default(&d);
    d.sample_rate = 48000; d.cylinders = 4; d.roughness = 0.0f; d.intake_noise = 0.0f;
    nue_engine_synth e = nullptr;
    CHECK_EQ(nue_engine_synth_create(&d, &e), NUE_OK);
    nue_engine_state st;
    NUE_STRUCT_INIT(&st);
    st.rpm = 3000; st.throttle = 0.5f;
    nue_engine_synth_set_state(e, &st);
    std::vector<float> x(48000);
    nue_engine_synth_render(e, x.data(), 48000);                 // let it glide
    nue_engine_synth_render(e, x.data(), 48000);
    CHECK_NEAR(nue_engine_synth_firing_hz(e), 100.0, 0.5);       // 3000 rpm, 4 cylinders: 2 firings per revolution = 100 Hz
    const double f1 = amp_at(x.data(), x.size(), 100.0, 48000), f2 = amp_at(x.data(), x.size(), 200.0, 48000), off = amp_at(x.data(), x.size(), 137.0, 48000);
    std::printf("  3000 rpm: 100 Hz %.3f, 200 Hz %.3f, 137 Hz %.4f\n", f1, f2, off);
    CHECK(f1 > 0.05 && f2 > 0.02);
    CHECK(f1 > 10 * off);
    double peak = 0;
    for (float v : x) { CHECK(std::isfinite(v)); peak = std::max(peak, double(std::fabs(v))); }
    CHECK(peak <= 1.0 && peak > 0.05);
    // the note rises with the revs
    st.rpm = 6000;
    nue_engine_synth_set_state(e, &st);
    nue_engine_synth_render(e, x.data(), 48000);
    nue_engine_synth_render(e, x.data(), 48000);
    CHECK_NEAR(nue_engine_synth_firing_hz(e), 200.0, 1.0);
    CHECK(amp_at(x.data(), x.size(), 200.0, 48000) > 10 * amp_at(x.data(), x.size(), 237.0, 48000));
    // more load -> brighter (more energy in the upper harmonics relative to the fundamental)
    auto brightness = [&](float thr) {
        nue_engine_synth e2 = nullptr;
        nue_engine_synth_create(&d, &e2);
        nue_engine_state s2;
        NUE_STRUCT_INIT(&s2);
        s2.rpm = 3000; s2.throttle = thr;
        nue_engine_synth_set_state(e2, &s2);
        std::vector<float> y(96000);
        nue_engine_synth_render(e2, y.data(), 96000);
        double hi = 0;
        for (int h = 4; h <= 10; ++h) hi += amp_at(&y[48000], 48000, 100.0 * h, 48000);
        const double lo = amp_at(&y[48000], 48000, 100.0, 48000);
        nue_engine_synth_destroy(e2);
        return hi / lo;
    };
    const double b_lo = brightness(0.0f), b_hi = brightness(1.0f);
    std::printf("  harmonic ratio: coast %.3f, full load %.3f\n", b_lo, b_hi);
    CHECK(b_hi > b_lo);
    // the turbo adds a whine that grows with boost; the limiter chops the note
    nue_engine_synth_destroy(e);
    d.turbo = 1.0f;
    CHECK_EQ(nue_engine_synth_create(&d, &e), NUE_OK);
    st.rpm = 4000; st.throttle = 1.0f; st.boost = 1.0f;
    nue_engine_synth_set_state(e, &st);
    std::vector<float> w(48000 * 8);
    nue_engine_synth_render(e, w.data(), uint32_t(w.size()));
    double whine = 0;
    for (double f = 3000; f <= 12000; f += 100) whine = std::max(whine, amp_at(&w[48000 * 6], 24000, f, 48000));
    CHECK(whine > 0.004);
    st.limiter = NUE_TRUE; st.boost = 0.0f;
    nue_engine_synth_set_state(e, &st);
    std::vector<float> cut(48000);
    nue_engine_synth_render(e, cut.data(), 48000);
    nue_engine_synth_render(e, cut.data(), 48000);
    double quiet = 1e9, loud = 0;
    for (size_t i = 0; i + 480 < cut.size(); i += 480) { double e2 = 0; for (size_t k = 0; k < 480; ++k) e2 += double(cut[i + k]) * cut[i + k]; quiet = std::min(quiet, e2); loud = std::max(loud, e2); }
    CHECK(loud > 4.0 * quiet);                                   // the fuel cut is audible as a modulation of the level
    nue_engine_synth_destroy(e);
    // determinism
    nue_engine_synth a = nullptr, b = nullptr;
    nue_engine_synth_desc_default(&d);
    nue_engine_synth_create(&d, &a); nue_engine_synth_create(&d, &b);
    std::vector<float> ya(4800), yb(4800);
    nue_engine_synth_render(a, ya.data(), 4800); nue_engine_synth_render(b, yb.data(), 4800);
    CHECK(ya == yb);
    nue_engine_synth_destroy(a); nue_engine_synth_destroy(b);
    d.cylinders = 0;
    CHECK_EQ(nue_engine_synth_create(&d, &e), NUE_ERR_INVALID_ARGUMENT);
}

TEST_CASE(sweep_player_scrubs_a_recorded_rev_sweep) {
    // A fake recording: eight segments, each a pure tone whose frequency is rpm/60*2 (a 4 cylinder engine) at the rpm the segment stands for, with whole cycles.
    const uint32_t rate = 24000, nseg = 8;
    const float rpm_min = 1200, rpm_max = 8400;                  // 20 Hz .. 140 Hz firing
    std::vector<float> pcm;
    std::vector<uint32_t> grain, rpm_pos;
    grain.push_back(0);
    std::vector<double> seg_freq;
    for (uint32_t s = 0; s < nseg; ++s) {
        const float rpm = rpm_min + (rpm_max - rpm_min) * (float(s) + 0.5f) / float(nseg);
        const double f = double(rpm) / 60.0 * 2.0;
        const uint32_t cycles = uint32_t(std::ceil(0.12 * f));                 // about 120 ms
        const uint32_t len = uint32_t(std::lround(double(cycles) * rate / f));
        const double f_exact = double(cycles) * rate / double(len);            // exactly whole cycles in the segment
        seg_freq.push_back(f_exact);
        for (uint32_t i = 0; i < len; ++i) pcm.push_back(float(0.6 * std::sin(2.0 * kPi * f_exact * double(i) / rate)));
        grain.push_back(uint32_t(pcm.size()));
    }
    // rpm_pos: 9 points from rpm_min to rpm_max, at the segment boundaries
    for (uint32_t i = 0; i <= nseg; ++i) rpm_pos.push_back(std::min<uint32_t>(grain[i], uint32_t(pcm.size() - 1)));
    nue_engine_sweep_desc d;
    NUE_STRUCT_INIT(&d);
    d.pcm = pcm.data(); d.frames = uint32_t(pcm.size()); d.sample_rate = rate; d.rpm_min = rpm_min; d.rpm_max = rpm_max;
    d.rpm_pos = rpm_pos.data(); d.rpm_count = uint32_t(rpm_pos.size()); d.grain = grain.data(); d.grain_count = uint32_t(grain.size());
    nue_engine_sweep sw = nullptr;
    CHECK_EQ(nue_engine_sweep_create(&d, &sw), NUE_OK);
    if (!sw) return;
    for (float rpm : {2100.0f, 4500.0f, 6900.0f, 7900.0f}) {
        std::vector<float> out(24000);
        for (uint32_t o = 0; o < out.size(); o += 480) nue_engine_sweep_render(sw, rpm, &out[o], 480);
        const double want = double(rpm) / 60.0 * 2.0;
        const double got = dominant(&out[4800], 19200, rate, want * 0.9, want * 1.1, 0.25);
        std::printf("  rpm %.0f: wanted %.1f Hz, heard %.2f Hz\n", rpm, want, got);
        CHECK_NEAR(got, want, want * 0.03);
        double peak = 0;
        for (float v : out) peak = std::max(peak, double(std::fabs(v)));
        CHECK(peak < 0.9);
    }
    // sweeping the rpm up smoothly: the output has no jumps beyond what the loudest tone allows
    std::vector<float> run;
    for (int blk = 0; blk < 100; ++blk) {
        float buf[240];
        nue_engine_sweep_render(sw, 1500.0f + float(blk) * 60.0f, buf, 240);
        run.insert(run.end(), buf, buf + 240);
    }
    double max_jump = 0;
    for (size_t i = 1; i < run.size(); ++i) max_jump = std::max(max_jump, double(std::fabs(run[i] - run[i - 1])));
    std::printf("  largest sample step during the sweep: %.3f\n", max_jump);
    CHECK(max_jump < 0.35);                                      // a 140 Hz tone of 0.6 moves 0.04 per sample; cross-fades may add a little
    nue_engine_sweep_destroy(sw);
    d.grain_count = 1;
    CHECK_EQ(nue_engine_sweep_create(&d, &sw), NUE_ERR_INVALID_ARGUMENT);
}

TEST_CASE(haptics_split_rumble_and_buzz) {
    nue_haptics h = nullptr;
    CHECK_EQ(nue_haptics_create(48000, &h), NUE_OK);
    nue_haptics_out o;
    NUE_STRUCT_INIT(&o);
    auto run = [&](const std::vector<float>& x, uint32_t ch) {
        nue_haptics_reset(h);
        for (size_t f = 0; f + 480 <= x.size() / ch; f += 480) nue_haptics_process(h, &x[f * ch], 480, ch, &o);
    };
    // 50 Hz bass: rumble, no buzz
    run(sine(50.0, 48000, 24000, 0.6), 1);
    std::printf("  50 Hz: low %.2f high %.2f\n", o.low_motor, o.high_motor);
    CHECK(o.low_motor > 0.7 && o.high_motor < 0.1);
    // 4 kHz: buzz, no rumble
    run(sine(4000.0, 48000, 24000, 0.6), 1);
    std::printf("  4 kHz: low %.2f high %.2f\n", o.low_motor, o.high_motor);
    CHECK(o.high_motor > 0.7 && o.low_motor < 0.05);
    // silence
    run(std::vector<float>(24000, 0.0f), 1);
    CHECK_EQ(o.low_motor, 0.0f);
    CHECK_EQ(o.high_motor, 0.0f);
    // release: after a burst the motors fade gradually, not at once, and the gain scales them
    std::vector<float> burst(48000, 0.0f);
    auto bass = sine(60.0, 48000, 4800, 0.3);
    std::copy(bass.begin(), bass.end(), burst.begin());
    nue_haptics_reset(h);
    float at_end = 0, after_20ms = 0, after_300ms = 0;
    for (size_t f = 0; f < 24000; f += 480) {
        nue_haptics_process(h, &burst[f], 480, 1, &o);
        if (f == 4320) at_end = o.low_motor;
        if (f == 5280) after_20ms = o.low_motor;
        if (f == 18720) after_300ms = o.low_motor;
    }
    CHECK(at_end > 0.4 && at_end < 1.0);
    CHECK(after_20ms > 0.0f && after_20ms < at_end);
    CHECK(after_20ms > 0.5f * at_end);
    CHECK(after_300ms < 0.1f * at_end);
    run(sine(50.0, 48000, 24000, 0.15), 1);
    const float full_gain = o.low_motor;
    CHECK_EQ(nue_haptics_set_gain(h, 0.5f, 1.0f), NUE_OK);
    run(sine(50.0, 48000, 24000, 0.15), 1);
    CHECK_NEAR(o.low_motor, 0.5f * full_gain, 0.03);
    // channels are summed
    std::vector<float> st(24000 * 2);
    for (size_t i = 0; i < 24000; ++i) st[i * 2] = st[i * 2 + 1] = float(0.6 * std::sin(2.0 * kPi * 50.0 * double(i) / 48000.0));
    nue_haptics_set_gain(h, 1.0f, 1.0f);
    run(st, 2);
    CHECK(o.low_motor > 0.7);
    nue_haptics_destroy(h);
}

TEST_CASE(latency_tracker_smooths_and_detects_a_new_route) {
    nue_latency_tracker t = nullptr;
    CHECK_EQ(nue_latency_tracker_create(0, 0, &t), NUE_OK);
    nue_latency_info i;
    NUE_STRUCT_INIT(&i);
    const float wired[] = {22, 23, 22, 24, 22, 23, 22, 22};
    for (float v : wired) nue_latency_tracker_add(t, v);
    CHECK_EQ(nue_latency_tracker_get(t, &i), NUE_OK);
    CHECK_NEAR(i.smoothed_ms, 22.0, 1.01);
    CHECK_EQ(i.cls, NUE_LATENCY_WIRED);
    CHECK_EQ(i.video_delay_ms, 0.0f);
    CHECK(!i.route_changed);
    // a single spike is ignored
    nue_latency_tracker_add(t, 400.0f);
    nue_latency_tracker_get(t, &i);
    CHECK_NEAR(i.smoothed_ms, 22.0, 1.01);
    CHECK(!i.route_changed);
    // Bluetooth headphones connect: two samples on the other side of the jump are a new route; the average restarts there
    for (int k = 0; k < 6; ++k) nue_latency_tracker_add(t, 180.0f + float(k % 3));
    nue_latency_tracker_get(t, &i);
    CHECK(i.route_changed);
    CHECK_NEAR(i.smoothed_ms, 181.0, 2.0);
    CHECK_EQ(i.cls, NUE_LATENCY_WIRELESS);
    CHECK_NEAR(i.video_delay_ms, 161.0, 2.0);
    nue_latency_tracker_get(t, &i);
    CHECK(!i.route_changed);                                      // reported once
    CHECK_EQ(nue_latency_classify(10.0f), NUE_LATENCY_WIRED);
    CHECK_EQ(nue_latency_classify(80.0f), NUE_LATENCY_WIRELESS_LOW);
    CHECK_EQ(nue_latency_classify(200.0f), NUE_LATENCY_WIRELESS);
    CHECK_EQ(nue_latency_classify(400.0f), NUE_LATENCY_WIRELESS_HIGH);
    nue_latency_tracker_destroy(t);
}

TEST_MAIN_BEGIN
    RUN(stretch_changes_speed_and_pitch_independently);
    RUN(stretch_streams_in_blocks_and_keeps_channels_apart);
    RUN(engine_synth_follows_rpm_and_load);
    RUN(sweep_player_scrubs_a_recorded_rev_sweep);
    RUN(haptics_split_rumble_and_buzz);
    RUN(latency_tracker_smooths_and_detects_a_new_route);
TEST_MAIN_END
