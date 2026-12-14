// Exact reverse search for the directed elevation objective.
// The public interface sees ordinary input arrays only.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace {
using Clock = std::chrono::steady_clock;
constexpr int side = 256;
constexpr int bands = 256;
constexpr double width = 29.5;
constexpr double infinity = std::numeric_limits<double>::infinity();
constexpr double cardinal = 30.0;
constexpr double diagonal = 30.0 * 1.4142135623730950488;
enum Code { unreachable = -1, timeout = -2, budget = -3, invalid = -4 };

struct Work {
    int expanded = 0;
    int operations = 0;
    int reached = 0;
    int skipped = 0;
};

struct Engine {
    std::array<std::vector<int>, bands> queues;
    std::vector<double> height, dist, potential;
    std::vector<int> parent, layer;

    int search(int n, int m, const double *terrain, const unsigned char *wall, int sr, int sc,
               int gr, int gc, double weight, double wall_ms, int max_exp, int max_ops,
               int max_states, int *output, Work &work) {
        const auto begin = Clock::now();
        const auto late = [&]() {
            return std::chrono::duration<double, std::milli>(Clock::now() - begin).count() >=
                   wall_ms;
        };
        if (n <= 0 || n > side || m <= 0 || m > side || !(weight >= 0 && weight <= 62.4))
            return invalid;
        if (sr < 0 || sr >= n || gr < 0 || gr >= n || sc < 0 || sc >= m || gc < 0 || gc >= m)
            return invalid;
        if (wall[sr * m + sc] || wall[gr * m + gc]) return invalid;
        if (wall_ms <= 0) return timeout;

        // Input normalization includes blocked cells, just as in the task.
        double lo = infinity, hi = -infinity;
        for (int k = 0; k < n * m; ++k) {
            if (!std::isfinite(terrain[k])) return invalid;
            lo = std::min(lo, terrain[k]);
            hi = std::max(hi, terrain[k]);
        }
        const double span = hi == lo ? 1.0 : hi - lo;
        if (!std::isfinite(span)) return invalid;
        const int pitch = m + 2, volume = (n + 2) * pitch;
        const int start = (sr + 1) * pitch + 1 + sc, goal = (gr + 1) * pitch + 1 + gc;
        parent.resize(volume);
        layer.resize(volume);
        height.resize(volume);
        dist.assign(volume, -1.0);
        potential.assign(volume, 0.0);

        std::array<double, side> ring;
        ring.fill(1.0);
        for (int i = 0; i < n; ++i) {
            for (int j = 0; j < m; ++j) {
                const int v = (i + 1) * pitch + j + 1;
                if (wall[i * m + j]) continue;
                const double z = (terrain[i * m + j] - lo) / span;
                dist[v] = infinity;
                height[v] = 1.0 + weight * z;
                int radius = std::max(std::abs(i - sr), std::abs(j - sc));
                ring[radius] = std::min(ring[radius], z);
            }
        }

        // The reversed search moves toward the original start. Its step
        // price uses the cell being left. From radius r the path must
        // leave every inner Chebyshev shell, including r itself. Charge
        // only the height surcharge so every reduced arc still costs
        // at least 30 metres. An empty inner shell cannot be crossed.
        const double factor = cardinal * weight;
        ring[0] = 0.0;
        for (int r = 1; r < std::max(n, m); ++r)
            ring[r] = ring[r - 1] + factor * ring[r];
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < m; ++j)
                potential[(i + 1) * pitch + j + 1] =
                    ring[std::max(std::abs(i - sr), std::abs(j - sc))];

        const int delta[] = {-pitch, -1, 1, pitch, -pitch - 1, -pitch + 1, pitch - 1, pitch + 1};
        auto rank = [&](int u, double d) {
            d += potential[u];
            return static_cast<int>(d / width);
        };
        for (auto &q : queues)
            q.clear();
        int current = rank(goal, 0.0);
        dist[goal] = 0.0;
        layer[goal] = current;
        queues[current % bands].push_back(goal);
        int pending = 1;
        ++work.operations;
        ++work.reached;
        // Bucket width is strictly below the reduced edge minimum.
        // Entries in the current bucket cannot improve one another.
        // Even a diagonal step plus the largest potential increase
        // spans fewer than 256 buckets. Check both bounds at runtime.
        while (pending > 0) {
            auto &q = queues[current % bands];
            if (q.empty()) {
                ++current;
                continue;
            }
            if ((work.operations & 1023) < 12 && late()) return timeout;
            if (work.operations >= max_ops) return budget;
            ++work.operations;
            const int u = q.back();
            q.pop_back();
            --pending;
            if (layer[u] != current) {
                ++work.skipped;
                continue;
            }
            if (u == start) {
                int length = 0;
                for (int v = start; length < n * m; v = parent[v]) {
                    output[2 * length] = v / pitch - 1;
                    output[2 * length + 1] = v % pitch - 1;
                    ++length;
                    if (v == goal) return late() ? timeout : length;
                }
                return invalid;
            }
            if (work.expanded >= max_exp) return budget;
            ++work.expanded;
            const double adj = dist[u] + cardinal * height[u];
            const double diag = dist[u] + diagonal * height[u];
            for (int k = 0; k < 8; ++k) {
                const int v = u + delta[k];
                const double d = k < 4 ? adj : diag;
                const double old = dist[v];
                if (d < old) {
                    int next = rank(v, d);
                    if (next <= current || next - current >= bands) return invalid;
                    if (old == infinity) {
                        if (work.reached >= max_states) return budget;
                        ++work.reached;
                    }
                    if (old == infinity || layer[v] != next) {
                        if (work.operations >= max_ops) return budget;
                        queues[next % bands].push_back(v);
                        ++work.operations;
                        ++pending;
                    }
                    dist[v] = d;
                    parent[v] = u;
                    layer[v] = next;
                } else if (d == old) {
                    // Resolve true ties in a traversal-independent order.
                    int p = parent[v];
                    if (dist[u] < dist[p] || (dist[u] == dist[p] && u > p)) parent[v] = u;
                }
            }
        }
        return unreachable;
    }
};
} // namespace

extern "C" int route(int n, int m, const double *terrain, const unsigned char *obstacles, int sr,
                     int sc, int gr, int gc, double weight, double wall_ms, int max_exp,
                     int max_ops, int max_states, int *output, int *counters) noexcept {
    Work work;
    int answer = invalid;
    try {
        // Reuse allocation capacity. Each call clears all queues and
        // initializes distances before consulting any predecessor.
        thread_local Engine engine;
        answer = engine.search(n, m, terrain, obstacles, sr, sc, gr, gc, weight, wall_ms, max_exp,
                               max_ops, max_states, output, work);
    } catch (...) {
        answer = invalid;
    }
    counters[0] = work.expanded;
    counters[1] = work.operations;
    counters[2] = work.reached;
    counters[3] = work.skipped;
    return answer;
}
