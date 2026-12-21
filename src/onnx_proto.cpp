#include "onnx_model_builder.hpp"
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace {

class ProtoWriter {
public:
    std::vector<uint8_t> buf;

    void write_varint(uint64_t v) {
        while (v >= 0x80) {
            buf.push_back(static_cast<uint8_t>((v & 0x7F) | 0x80));
            v >>= 7;
        }
        buf.push_back(static_cast<uint8_t>(v));
    }

    void write_tag(uint32_t field, uint32_t wire) { write_varint((field << 3) | wire); }
    void write_int64(uint32_t field, int64_t v) { write_tag(field, 0); write_varint(static_cast<uint64_t>(v)); }

    void write_string(uint32_t field, const std::string& s) {
        write_tag(field, 2);
        write_varint(s.size());
        buf.insert(buf.end(), s.begin(), s.end());
    }

    void write_bytes(uint32_t field, const std::vector<uint8_t>& data) {
        write_tag(field, 2);
        write_varint(data.size());
        buf.insert(buf.end(), data.begin(), data.end());
    }

    void write_float_raw(const std::vector<float>& vals) {
        const auto* ptr = reinterpret_cast<const uint8_t*>(vals.data());
        buf.insert(buf.end(), ptr, ptr + vals.size() * sizeof(float));
    }
};

std::vector<uint8_t> make_value_info(const std::string& name, int32_t elem_type, const std::vector<int64_t>& dims) {
    ProtoWriter shape_w;
    for (int64_t d : dims) {
        ProtoWriter dim_w;
        dim_w.write_int64(1, d);
        shape_w.write_bytes(1, dim_w.buf);
    }
    ProtoWriter tensor_w, type_w, vi_w;
    tensor_w.write_int64(1, elem_type);
    tensor_w.write_bytes(2, shape_w.buf);
    type_w.write_bytes(1, tensor_w.buf);
    vi_w.write_string(1, name);
    vi_w.write_bytes(2, type_w.buf);
    return vi_w.buf;
}

std::vector<uint8_t> make_tensor_float(const std::string& name, const std::vector<int64_t>& dims, const std::vector<float>& vals) {
    ProtoWriter w, raw_w;
    for (int64_t d : dims) w.write_int64(1, d);
    w.write_int64(2, 1); // FLOAT
    w.write_string(8, name);
    raw_w.write_float_raw(vals);
    w.write_bytes(9, raw_w.buf);
    return w.buf;
}

std::vector<uint8_t> make_attr_ints(const std::string& name, const std::vector<int64_t>& vals) {
    ProtoWriter w;
    w.write_string(1, name);
    w.write_int64(20, 7); // INTS
    for (int64_t v : vals) w.write_int64(8, v);
    return w.buf;
}

std::vector<uint8_t> make_node(
    const std::string& op,
    const std::vector<std::string>& ins,
    const std::vector<std::string>& outs,
    const std::vector<std::vector<uint8_t>>& attrs = {}
) {
    ProtoWriter w;
    for (const auto& i : ins) w.write_string(1, i);
    for (const auto& o : outs) w.write_string(2, o);
    w.write_string(4, op);
    for (const auto& a : attrs) w.write_bytes(5, a);
    return w.buf;
}

} // namespace

bool export_moe10_onnx(
    const std::filesystem::path& output_path,
    const std::vector<float>& w1,
    const std::vector<float>& b1,
    const std::vector<float>& w2,
    const std::vector<float>& b2
) {
    ProtoWriter graph;
    graph.write_string(2, "R2D2Frets_10Workers_MoE");

    graph.write_bytes(1, make_node("Conv", {"mel_input", "w1", "b1"}, {"workers_raw"}, {
        make_attr_ints("kernel_shape", {64, 3}),
        make_attr_ints("strides", {1, 1}),
        make_attr_ints("pads", {0, 1, 0, 1})
    }));
    graph.write_bytes(1, make_node("Relu", {"workers_raw"}, {"workers_act"}));
    graph.write_bytes(1, make_node("Conv", {"workers_act", "w2", "b2"}, {"fused_out"}, {
        make_attr_ints("kernel_shape", {1, 1}),
        make_attr_ints("strides", {1, 1})
    }));
    // Format natif NCHW [1, 5, 1, 128] -> traduit sans erreur en NHWC [1, 1, 128, 5] par Hailo DFC
    graph.write_bytes(1, make_node("Sigmoid", {"fused_out"}, {"fret_probs"}));

    graph.write_bytes(5, make_tensor_float("w1", {50, 1, 64, 3}, w1));
    graph.write_bytes(5, make_tensor_float("b1", {50}, b1));
    graph.write_bytes(5, make_tensor_float("w2", {5, 50, 1, 1}, w2));
    graph.write_bytes(5, make_tensor_float("b2", {5}, b2));

    graph.write_bytes(11, make_value_info("mel_input", 1, {1, 1, 64, 128}));
    graph.write_bytes(12, make_value_info("fret_probs", 1, {1, 5, 1, 128}));

    ProtoWriter opset, model;
    opset.write_int64(2, 11);
    model.write_int64(1, 7);
    model.write_bytes(8, opset.buf);
    model.write_string(2, "R2D2Engine2D_MoE10");
    model.write_bytes(7, graph.buf);

    if (output_path.has_parent_path()) std::filesystem::create_directories(output_path.parent_path());
    std::ofstream out(output_path, std::ios::binary);
    if (!out.is_open()) return false;
    out.write(reinterpret_cast<const char*>(model.buf.data()), model.buf.size());
    return true;
}
