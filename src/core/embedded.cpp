#include "core/embedded.hpp"
#include <cmath>
#include <cstring>

std::vector<parts::Embedded> parts::find_embedded(const std::vector<float>& xyz, const std::vector<const Model*>& wanted) {
    std::vector<Embedded> out;
    const size_t total = xyz.size() / 3;
    const auto gap = [](const float* a, const float* b) { return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]); };
    for (const Model* model : wanted) {
        const size_t count = model->vertex_count;
        if (count < 24 || count > total) continue;
        // Distances entre sommets voisins : les memes quelle que soit la place de la piece.
        constexpr size_t STEPS = 16;
        float step[STEPS];
        std::vector<float> own(count * 3);
        for (size_t i = 0; i < count; ++i) std::memcpy(&own[i * 3], &model->vertices[i * VERTEX_BYTES], 12);
        for (size_t i = 0; i < STEPS; ++i) step[i] = gap(&own[i * 3], &own[i * 3 + 3]);
        for (size_t at = 0; at + count <= total; ++at) {
            size_t i = 0;
            while (i < STEPS && std::abs(gap(&xyz[(at + i) * 3], &xyz[(at + i) * 3 + 3]) - step[i]) < 2e-4f) ++i;
            if (i < STEPS) continue;
            std::vector<unsigned char> raw(count * VERTEX_BYTES);
            for (size_t v = 0; v < count; ++v) std::memcpy(&raw[v * VERTEX_BYTES], &xyz[(at + v) * 3], 12);
            Embedded found{model, unsigned(at), {}};
            if (!placed(*model, raw.data(), found.place)) continue;
            out.push_back(found);
            at += count - 1;
        }
    }
    return out;
}

std::vector<std::pair<unsigned, unsigned>> parts::moving_runs(const std::vector<unsigned>& indices, const Embedded& found, size_t part) {
    std::vector<std::pair<unsigned, unsigned>> runs;
    const std::vector<bool>& moving = found.model->parts[part].moving;
    const auto moves = [&](unsigned v) { return v >= found.first && v - found.first < moving.size() && moving[v - found.first]; };
    for (unsigned i = 0; i + 2 < indices.size(); i += 3) {
        if (!moves(indices[i]) || !moves(indices[i + 1]) || !moves(indices[i + 2])) continue;
        if (!runs.empty() && runs.back().first + runs.back().second == i) runs.back().second += 3;
        else runs.push_back({i, 3});
    }
    return runs;
}
