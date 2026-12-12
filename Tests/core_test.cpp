#include "../Source/SpectrumEngine.h"
#include <cstdio>
#include <string>
#include <sys/wait.h>
#include <thread>
using namespace msa;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)

int main()
{
    Hub hub;
    CHECK (hub.ok());
    SpectrumEngine eng; eng.setOrder (13);
    const int N = eng.fftSize();
    const float sr = 48000.f;

    // child process = a "Send" instance in another process
    pid_t pid = fork();
    if (pid == 0)
    {
        Hub h; uint64_t id = 0xABCDEF01ull + (uint64_t) getpid();
        int a = h.claim (id), b = h.claim (id + 1);
        h.setMeta (a, "Kick", 0xffff0000u, 48000);
        h.setMeta (b, "Bass", 0xff00ff00u, 48000);
        std::vector<float> x (512), y (512);
        for (int blk = 0; blk < 60; ++blk)
        {
            for (int i = 0; i < 512; ++i)
            {
                const double t = (double) (blk * 512 + i) / 48000.0;
                x[(size_t) i] = 0.5f * (float) std::sin (2 * 3.14159265358979 * 1000.0 * t);
                y[(size_t) i] = 0.1f * (float) std::sin (2 * 3.14159265358979 * 100.0 * t);
            }
            h.push (a, x.data(), 512); h.push (b, y.data(), 512);
            std::this_thread::sleep_for (std::chrono::milliseconds (2));
        }
        std::this_thread::sleep_for (std::chrono::milliseconds (400));
        h.release (a, id); h.release (b, id + 1);
        _exit (0);
    }

    std::this_thread::sleep_for (std::chrono::milliseconds (250));
    for (int u = 0; u < 20; ++u) eng.update (hub, 30.f, 0.001f);
    int found = 0;
    for (int s = 0; s < kMaxSlots; ++s)
    {
        const auto& t = eng.spectra[s];
        if (! t.active) continue;
        ++found;
        int peak = 0;
        for (int k = 1; k < N / 2; ++k) if (t.db[(size_t) k] > t.db[(size_t) peak]) peak = k;
        const float f = peak * sr / N;
        char nm[kNameLen]; hub.readName (s, nm);
        std::printf ("slot %d '%s' peak %.1f Hz  %.2f dB  colour %08x\n", s, nm, f,
                     t.db[(size_t) peak], hub.data()->slots[s].colour.load());
        if (std::string (nm) == "Kick") { CHECK (std::fabs (f - 1000.f) < 12.f); CHECK (std::fabs (t.db[(size_t) peak] - (-6.02f)) < 1.0f); }
        if (std::string (nm) == "Bass") { CHECK (std::fabs (f - 100.f) < 12.f);  CHECK (std::fabs (t.db[(size_t) peak] - (-20.0f)) < 1.0f); }
    }
    CHECK (found == 2);
    int st = 0; waitpid (pid, &st, 0);
    CHECK (WIFEXITED (st) && WEXITSTATUS (st) == 0);
    std::this_thread::sleep_for (std::chrono::milliseconds (1700));
    eng.update (hub, 30.f, 0.05f);
    int still = 0; for (auto& t : eng.spectra) still += t.active;
    CHECK (still == 0);                       // released slots disappear
    std::printf (fails ? "FAILED\n" : "ALL OK\n");
    return fails;
}
