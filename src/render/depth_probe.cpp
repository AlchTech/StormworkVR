#include "depth_probe.hpp"
#include "render_gl.hpp"

namespace {
constexpr GLenum PACK_BUFFER = 0x88EB, READ_FRAMEBUFFER = 0x8CA8, STREAM_READ = 0x88E1;
void(APIENTRY* GenBuffers)(GLsizei, GLuint*);
void(APIENTRY* BindBuffer)(GLenum, GLuint);
void(APIENTRY* BufferData)(GLenum, ptrdiff_t, const void*, GLenum);
void(APIENTRY* GetBufferSubData)(GLenum, ptrdiff_t, ptrdiff_t, void*);
void(APIENTRY* BindFramebuffer)(GLenum, GLuint);
}  // namespace

bool DepthProbe::install() {
    return ready_ = load_gl(GenBuffers, "glGenBuffers") && load_gl(BindBuffer, "glBindBuffer") && load_gl(BufferData, "glBufferData") &&
                    load_gl(GetBufferSubData, "glGetBufferSubData") && load_gl(BindFramebuffer, "glBindFramebuffer");
}

void DepthProbe::read(GLuint framebuffer, GLuint restore, const stereo::View& view, int width, int height) {
    turn_ = !turn_;  // une image sur deux suffit
    if (!turn_ || !ready_ || !framebuffer || wanted_.empty() || wanted_.size() > MOST) return;
    index_ = (index_ + 1) % 4;
    Read& read = reads_[index_];
    if (!read.buffer) {
        GenBuffers(1, &read.buffer);
        BindBuffer(PACK_BUFFER, read.buffer);
        BufferData(PACK_BUFFER, MOST * 4, nullptr, STREAM_READ);
    }
    BindBuffer(PACK_BUFFER, read.buffer);
    BindFramebuffer(READ_FRAMEBUFFER, framebuffer);
    read.points = wanted_;
    read.range.assign(wanted_.size(), 0);
    read.valid.assign(wanted_.size(), false);
    const cam::Mat4 to_eye = cam::rigid_inverse(view.pose);
    const cam::Fov& f = view.fov;
    for (size_t i = 0; i < wanted_.size(); ++i) {
        const cam::Vec3& p = wanted_[i];
        const double z = -(to_eye.at(2, 0) * p.x + to_eye.at(2, 1) * p.y + to_eye.at(2, 2) * p.z + to_eye.at(2, 3));
        if (z < 0.05) continue;
        const double x = (to_eye.at(0, 0) * p.x + to_eye.at(0, 1) * p.y + to_eye.at(0, 2) * p.z + to_eye.at(0, 3)) / z;
        const double y = (to_eye.at(1, 0) * p.x + to_eye.at(1, 1) * p.y + to_eye.at(1, 2) * p.z + to_eye.at(1, 3)) / z;
        const int column = int((x - f.left) / (f.right - f.left) * width), row = int((y - f.down) / (f.up - f.down) * height);
        if (column < 0 || row < 0 || column >= width || row >= height) continue;
        glReadPixels(column, row, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, reinterpret_cast<void*>(i * 4));
        read.range[i] = z;
        read.valid[i] = true;
    }
    read.waiting = true;
    BindFramebuffer(READ_FRAMEBUFFER, restore);
    BindBuffer(PACK_BUFFER, 0);
}

bool DepthProbe::result(std::vector<cam::Vec3>& points, std::vector<double>& clearance) {
    Read& read = reads_[(index_ + 1) % 4];
    if (!read.waiting) return false;
    read.waiting = false;
    float depth[MOST]{};
    BindBuffer(PACK_BUFFER, read.buffer);
    GetBufferSubData(PACK_BUFFER, 0, ptrdiff_t(read.points.size() * 4), depth);
    BindBuffer(PACK_BUFFER, 0);
    points = read.points;
    clearance.clear();
    for (size_t i = 0; i < points.size(); ++i)
        clearance.push_back(read.valid[i] ? cam::metres_from_depth(depth[i]) - read.range[i] : 1000);
    return true;
}
