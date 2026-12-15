// cv link — OpenCV image operators over anyptr<cv::Mat> handles
#include "cv_util.h"
#include "cv_xform.h"

#ifdef _WIN32
#    include "afile.h"
#endif

#include <opencv2/core.hpp>
#include <opencv2/core/utils/logger.hpp>
#include <opencv2/core/version.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/photo.hpp>

#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace {

    using namespace axc_cv;

    Trace* trace_arg(fwrap& _fw, size_t _i, const char* _fn, const char* _name) {
        alx::variant& v = req(_fw, _i, _fn, _name);
        if (!v.is<alx::anyptr>())
            fail(_fn, std::string("'") + _name + "' expected trace handle", error_type::TypeError);
        Trace* t = alx::anyptr_ex<Trace>::as(v.to<alx::anyptr>());
        if (!t)
            fail(_fn, std::string("'") + _name + "' is not a cv trace handle", error_type::TypeError);
        return t;
    }

    alx::variant wrap_trace(const Trace& _t) {
        return alx::variant(alx::anyptr_ex<Trace>::make_ref(new Trace(_t)));
    }

    alx::varmap trace_info_map(const Trace& _t) {
        alx::varmap r;
        r["width"] = alx::variant(static_cast<alx::int_64>(_t.size().width));
        r["height"] = alx::variant(static_cast<alx::int_64>(_t.size().height));
        r["origin_width"] = alx::variant(static_cast<alx::int_64>(_t.origin_size().width));
        r["origin_height"] = alx::variant(static_cast<alx::int_64>(_t.origin_size().height));
        const cv::Matx33d& m = _t.coord();
        alx::varvec mat;
        mat.reserve(9);
        for (int row = 0; row < 3; row++)
            for (int col = 0; col < 3; col++) mat.push_back(alx::variant(m(row, col)));
        r["matrix"] = alx::variant(std::move(mat));
        return r;
    }

    Xform* xform_ctx(fwrap& _fw, const char* _fn) {
        Xform* ctx = _fw.unwrap<Xform>();
        if (!ctx || ctx->empty()) fail(_fn, "invalid xform area");
        return ctx;
    }

    // --- enum parsing ---
    int read_flags(const char* _mode, const char* _fn) {
        if (std::strcmp(_mode, "color") == 0) return cv::IMREAD_COLOR;
        if (std::strcmp(_mode, "gray") == 0) return cv::IMREAD_GRAYSCALE;
        if (std::strcmp(_mode, "unchanged") == 0) return cv::IMREAD_UNCHANGED;
        fail(_fn, "mode must be color|gray|unchanged", error_type::ArgError);
    }

    int type_of(const std::string& _s, const char* _fn) {
        size_t c = _s.find('c');
        int depth = depth_of(c == std::string::npos ? _s : _s.substr(0, c), _fn);
        int channels = 1;
        if (c != std::string::npos) {
            int parsed = 0;
            for (size_t i = c + 1; i < _s.size(); i++) {
                if (_s[i] < '0' || _s[i] > '9' || parsed > CV_CN_MAX)
                    fail(_fn, "bad type '" + _s + "' (use 8u, 8uc3, 32fc1, ...)", error_type::ArgError);
                parsed = parsed * 10 + (_s[i] - '0');
            }
            if (parsed < 1 || parsed > CV_CN_MAX)
                fail(_fn, "bad type '" + _s + "' (use 8u, 8uc3, 32fc1, ...)", error_type::ArgError);
            channels = parsed;
        }
        return CV_MAKETYPE(depth, channels);
    }

    const char* depth_name(int _depth) {
        switch (_depth) {
        case CV_8U: return "8u";
        case CV_8S: return "8s";
        case CV_16U: return "16u";
        case CV_16S: return "16s";
        case CV_32S: return "32s";
        case CV_32F: return "32f";
        case CV_64F: return "64f";
        default: return "?";
        }
    }

    std::string type_name(int _type) {
        return std::string(depth_name(CV_MAT_DEPTH(_type))) + "c" + std::to_string(CV_MAT_CN(_type));
    }

    cv::Scalar color_of(std::int64_t _rgb, int _channels, const char* _fn, const char* _name) {
        if (_rgb < 0 || _rgb > 0XFFFFFF)
            fail(_fn, std::string("'") + _name + "' must be 0xRRGGBB", error_type::ArgError);
        auto r = (_rgb >> 16) & 0XFF, g = (_rgb >> 8) & 0XFF, b = _rgb & 0XFF;
        if (_channels == 1) return cv::Scalar(std::lround(0.299 * r + 0.587 * g + 0.114 * b));
        if (_channels == 4) return cv::Scalar(b, g, r, 255);
        return cv::Scalar(b, g, r);
    }

    int interp_of(const char* _s, const char* _fn) {
        if (std::strcmp(_s, "nearest") == 0) return cv::INTER_NEAREST;
        if (std::strcmp(_s, "linear") == 0) return cv::INTER_LINEAR;
        if (std::strcmp(_s, "cubic") == 0) return cv::INTER_CUBIC;
        if (std::strcmp(_s, "area") == 0) return cv::INTER_AREA;
        if (std::strcmp(_s, "lanczos") == 0) return cv::INTER_LANCZOS4;
        fail(_fn, std::string("unknown interpolation '") + _s + "'", error_type::ArgError);
    }

    int cvt_of(const std::string& _s, const char* _fn) {
        if (_s == "bgr2gray") return cv::COLOR_BGR2GRAY;
        if (_s == "rgb2gray") return cv::COLOR_RGB2GRAY;
        if (_s == "gray2bgr") return cv::COLOR_GRAY2BGR;
        if (_s == "gray2rgb") return cv::COLOR_GRAY2RGB;
        if (_s == "bgr2rgb") return cv::COLOR_BGR2RGB;
        if (_s == "rgb2bgr") return cv::COLOR_RGB2BGR;
        if (_s == "bgra2bgr") return cv::COLOR_BGRA2BGR;
        if (_s == "bgr2bgra") return cv::COLOR_BGR2BGRA;
        if (_s == "bgr2hsv") return cv::COLOR_BGR2HSV;
        if (_s == "hsv2bgr") return cv::COLOR_HSV2BGR;
        if (_s == "bgr2hls") return cv::COLOR_BGR2HLS;
        if (_s == "hls2bgr") return cv::COLOR_HLS2BGR;
        if (_s == "bgr2yuv") return cv::COLOR_BGR2YUV;
        if (_s == "yuv2bgr") return cv::COLOR_YUV2BGR;
        if (_s == "bgr2lab") return cv::COLOR_BGR2Lab;
        if (_s == "lab2bgr") return cv::COLOR_Lab2BGR;
        if (_s == "bgr2luv") return cv::COLOR_BGR2Luv;
        if (_s == "luv2bgr") return cv::COLOR_Luv2BGR;
        fail(_fn, "unknown color code '" + _s + "'", error_type::ArgError);
    }

    int thresh_of(const char* _s, const char* _fn) {
        if (std::strcmp(_s, "binary") == 0) return cv::THRESH_BINARY;
        if (std::strcmp(_s, "binary_inv") == 0) return cv::THRESH_BINARY_INV;
        if (std::strcmp(_s, "trunc") == 0) return cv::THRESH_TRUNC;
        if (std::strcmp(_s, "tozero") == 0) return cv::THRESH_TOZERO;
        if (std::strcmp(_s, "tozero_inv") == 0) return cv::THRESH_TOZERO_INV;
        if (std::strcmp(_s, "otsu") == 0) return cv::THRESH_BINARY | cv::THRESH_OTSU;
        if (std::strcmp(_s, "otsu_inv") == 0) return cv::THRESH_BINARY_INV | cv::THRESH_OTSU;
        if (std::strcmp(_s, "triangle") == 0) return cv::THRESH_BINARY | cv::THRESH_TRIANGLE;
        if (std::strcmp(_s, "triangle_inv") == 0) return cv::THRESH_BINARY_INV | cv::THRESH_TRIANGLE;
        fail(_fn, std::string("unknown threshold type '") + _s + "'", error_type::ArgError);
    }

    int morph_of(const std::string& _s, const char* _fn) {
        if (_s == "open") return cv::MORPH_OPEN;
        if (_s == "close") return cv::MORPH_CLOSE;
        if (_s == "gradient") return cv::MORPH_GRADIENT;
        if (_s == "tophat") return cv::MORPH_TOPHAT;
        if (_s == "blackhat") return cv::MORPH_BLACKHAT;
        if (_s == "hitmiss") return cv::MORPH_HITMISS;
        fail(_fn, "unknown morphology op '" + _s + "'", error_type::ArgError);
    }

    int norm_type_of(const char* _s, const char* _fn) {
        if (std::strcmp(_s, "minmax") == 0) return cv::NORM_MINMAX;
        if (std::strcmp(_s, "inf") == 0) return cv::NORM_INF;
        if (std::strcmp(_s, "l1") == 0) return cv::NORM_L1;
        if (std::strcmp(_s, "l2") == 0) return cv::NORM_L2;
        fail(_fn, std::string("unknown norm type '") + _s + "'", error_type::ArgError);
    }

    int cmp_op_of(const char* _s, const char* _fn) {
        if (std::strcmp(_s, "eq") == 0) return cv::CMP_EQ;
        if (std::strcmp(_s, "ne") == 0) return cv::CMP_NE;
        if (std::strcmp(_s, "gt") == 0) return cv::CMP_GT;
        if (std::strcmp(_s, "ge") == 0) return cv::CMP_GE;
        if (std::strcmp(_s, "lt") == 0) return cv::CMP_LT;
        if (std::strcmp(_s, "le") == 0) return cv::CMP_LE;
        fail(_fn, std::string("unknown compare op '") + _s + "'", error_type::ArgError);
    }

    int shape_of(const char* _s, const char* _fn) {
        if (std::strcmp(_s, "rect") == 0) return cv::MORPH_RECT;
        if (std::strcmp(_s, "cross") == 0) return cv::MORPH_CROSS;
        if (std::strcmp(_s, "ellipse") == 0) return cv::MORPH_ELLIPSE;
        fail(_fn, std::string("unknown kernel shape '") + _s + "'", error_type::ArgError);
    }

    int font_of(const char* _s, const char* _fn) {
        if (std::strcmp(_s, "simplex") == 0) return cv::FONT_HERSHEY_SIMPLEX;
        if (std::strcmp(_s, "plain") == 0) return cv::FONT_HERSHEY_PLAIN;
        if (std::strcmp(_s, "duplex") == 0) return cv::FONT_HERSHEY_DUPLEX;
        if (std::strcmp(_s, "complex") == 0) return cv::FONT_HERSHEY_COMPLEX;
        if (std::strcmp(_s, "triplex") == 0) return cv::FONT_HERSHEY_TRIPLEX;
        if (std::strcmp(_s, "complex_small") == 0) return cv::FONT_HERSHEY_COMPLEX_SMALL;
        if (std::strcmp(_s, "script_simplex") == 0) return cv::FONT_HERSHEY_SCRIPT_SIMPLEX;
        if (std::strcmp(_s, "script_complex") == 0) return cv::FONT_HERSHEY_SCRIPT_COMPLEX;
        fail(_fn, std::string("unknown font '") + _s + "'", error_type::ArgError);
    }

    std::vector<int> write_params(fwrap& _fw, size_t _i, const char* _fn) {
        std::vector<int> params;
        if (_fw.size() <= _i) return params;
        if (!_fw[_i].is<alx::varmap>())
            fail(_fn, "params expected map", error_type::TypeError);
        const alx::varmap& opts = _fw[_i].to<alx::varmap>();
        auto add = [&](const char* _key, int _id) {
            if (!opts.contain(_key)) return;
            const alx::variant& v = opts.value(_key);
            if (!v.is<alx::int_64>())
                fail(_fn, std::string("params.") + _key + " expected int", error_type::TypeError);
            params.push_back(_id);
            params.push_back(static_cast<int>(v.to<alx::int_64>()));
        };
        add("jpeg_quality", cv::IMWRITE_JPEG_QUALITY);
        add("png_compression", cv::IMWRITE_PNG_COMPRESSION);
        add("webp_quality", cv::IMWRITE_WEBP_QUALITY);
        add("tiff_compression", cv::IMWRITE_TIFF_COMPRESSION);
        return params;
    }

    int check_kdim(std::int64_t _v, const char* _fn, bool _allow_zero, bool _odd_only) {
        if (_v < 0 || _v > INT_MAX || (!_allow_zero && _v == 0))
            fail(_fn, _allow_zero ? "ksize out of range" : "ksize must be positive", error_type::ArgError);
        if (_odd_only && _v != 0 && (_v % 2 == 0))
            fail(_fn, "ksize must be odd", error_type::ArgError);
        return static_cast<int>(_v);
    }

    cv::Size ksize_of(fwrap& _fw, size_t _i, const char* _fn, bool _allow_zero, bool _odd_only) {
        const alx::variant& v = req(_fw, _i, _fn, "ksize");
        if (v.is<alx::int_64>()) {
            int k = check_kdim(v.to<alx::int_64>(), _fn, _allow_zero, _odd_only);
            return cv::Size(k, k);
        }
        if (v.is<alx::varvec>()) {
            const alx::varvec& list = v.to<alx::varvec>();
            if (list.size() != 2)
                fail(_fn, "'ksize' vec must have 2 elements [kw, kh]", error_type::ArgError);
            if (!list[0].is<alx::int_64>() || !list[1].is<alx::int_64>())
                fail(_fn, "'ksize' elements expected int", error_type::TypeError);
            int kw = check_kdim(list[0].to<alx::int_64>(), _fn, _allow_zero, _odd_only);
            int kh = check_kdim(list[1].to<alx::int_64>(), _fn, _allow_zero, _odd_only);
            return cv::Size(kw, kh);
        }
        fail(_fn, "'ksize' expected int or [kw, kh]", error_type::TypeError);
    }

    std::pair<double, double> sigma_or(fwrap& _fw, size_t _i, const char* _fn) {
        if (_i >= _fw.size()) return std::make_pair(0.0, 0.0);
        const alx::variant& v = _fw[_i];
        if (v.is<double>() || v.is<alx::int_64>()) {
            double s = number(_fw, _i, _fn, "sigma");
            if (s < 0.0) fail(_fn, "'sigma' must be non-negative", error_type::ArgError);
            return std::make_pair(s, 0.0);
        }
        if (v.is<alx::varvec>()) {
            const alx::varvec& list = v.to<alx::varvec>();
            if (list.size() != 2)
                fail(_fn, "'sigma' vec must have 2 elements [sigmaX, sigmaY]", error_type::ArgError);
            auto to_num = [&](const alx::variant& _e) -> double {
                if (_e.is<double>()) return _e.to<double>();
                if (_e.is<alx::int_64>()) return static_cast<double>(_e.to<alx::int_64>());
                fail(_fn, "'sigma' elements expected number", error_type::TypeError);
            };
            double sx = to_num(list[0]);
            double sy = to_num(list[1]);
            if (sx < 0.0 || sy < 0.0)
                fail(_fn, "'sigma' must be non-negative", error_type::ArgError);
            return std::make_pair(sx, sy);
        }
        fail(_fn, "'sigma' expected number or [sigmaX, sigmaY]", error_type::TypeError);
    }

    cv::Mat kernel_of(fwrap& _fw, size_t _kidx, size_t _shape_idx, const char* _fn) {
        const alx::variant& v = req(_fw, _kidx, _fn, "ksize");
        if (v.is<alx::anyptr>()) {
            if (_shape_idx < _fw.size() && !_fw[_shape_idx].null())
                fail(_fn, "'shape' cannot be used with a custom kernel", error_type::ArgError);
            return *image(_fw, _kidx, _fn, "ksize");
        }
        cv::Size sz = ksize_of(_fw, _kidx, _fn, false, false);
        const char* s =
            (_shape_idx < _fw.size() && !_fw[_shape_idx].null()) ? text(_fw, _shape_idx, _fn, "shape").c_str() : "rect";
        int shape = shape_of(s, _fn);
        return cv::getStructuringElement(shape, sz);
    }

    // --- IO ---
    void fn_imread(fwrap& _fw) {
        guard("imread", [&] {
            const std::string& path = text(_fw, 0, "imread", "path");
            int flags = read_flags(text_or(_fw, 1, "imread", "mode", "color"), "imread");
#ifdef _WIN32
            bool ok = false;
            const alx::bytes data = alx::file::read_all(path, &ok);
            if (!ok || data.empty() || data.size() > INT_MAX)
                fail("imread", "cannot read '" + path + "'");
            cv::Mat raw(1, static_cast<int>(data.size()), CV_8U, const_cast<alx::uint_8*>(data.data()));
            cv::Mat m = cv::imdecode(raw, flags);
#else
            cv::Mat m = cv::imread(path, flags);
#endif
            if (m.empty()) fail("imread", "cannot read '" + path + "'");
            _fw.freturn(wrap(std::move(m)));
        });
    }

    void fn_imwrite(fwrap& _fw) {
        guard("imwrite", [&] {
            const std::string& path = text(_fw, 0, "imwrite", "path");
            cv::Mat* m = image(_fw, 1, "imwrite", "img");
#ifdef _WIN32
            const alx::file_info fi(path);
            if (fi.suffix().empty()) fail("imwrite", "cannot write '" + path + "'");
            std::vector<unsigned char> buf;
            if (!cv::imencode(fi.suffix(), *m, buf, write_params(_fw, 2, "imwrite")) ||
                !alx::file::write_all(fi, buf.data(), buf.size(), false))
                fail("imwrite", "cannot write '" + path + "'");
#else
            if (!cv::imwrite(path, *m, write_params(_fw, 2, "imwrite")))
                fail("imwrite", "cannot write '" + path + "'");
#endif
            _fw.freturn(alx::variant(true));
        });
    }

    void fn_imdecode(fwrap& _fw) {
        guard("imdecode", [&] {
            const alx::bytes& b = bytes_arg(_fw, 0, "imdecode", "data");
            if (b.size() > INT_MAX) fail("imdecode", "data too large", error_type::ArgError);
            int flags = read_flags(text_or(_fw, 1, "imdecode", "mode", "color"), "imdecode");
            cv::Mat raw(1, static_cast<int>(b.size()), CV_8U, const_cast<alx::uint_8*>(b.data()));
            cv::Mat m = cv::imdecode(raw, flags);
            if (m.empty()) fail("imdecode", "cannot decode image data");
            _fw.freturn(wrap(std::move(m)));
        });
    }

    void fn_imencode(fwrap& _fw) {
        guard("imencode", [&] {
            cv::Mat* m = image(_fw, 0, "imencode", "img");
            std::string ext = text(_fw, 1, "imencode", "ext");
            if (ext.empty()) fail("imencode", "'ext' must not be empty", error_type::ArgError);
            if (ext.front() != '.') ext.insert(ext.begin(), '.');
            std::vector<unsigned char> buf;
            if (!cv::imencode(ext, *m, buf, write_params(_fw, 2, "imencode")))
                fail("imencode", "cannot encode as '" + ext + "'");
            _fw.freturn(alx::variant(alx::bytes(buf.data(), buf.size())));
        });
    }

    void fn_create(fwrap& _fw) {
        guard("create", [&] {
            int w = dimension(_fw, 0, "create", "width");
            int h = dimension(_fw, 1, "create", "height");
            int type = type_of(text(_fw, 2, "create", "type"), "create");
            cv::Scalar fill;
            if (_fw.size() > 3)
                fill = color_of(integer(_fw, 3, "create", "color"), CV_MAT_CN(type), "create", "color");
            cv::Mat m(h, w, type, fill);
            _fw.freturn(wrap(std::move(m)));
        });
    }

    void fn_clone(fwrap& _fw) {
        guard("clone", [&] {
            cv::Mat* m = image(_fw, 0, "clone", "img");
            _fw.freturn(wrap(m->clone()));
        });
    }

    template <typename T, typename OutT>
    alx::variant read_pixel_typed(const cv::Mat& _m, int _x, int _y) {
        const int cn = _m.channels();
        const T* p = _m.ptr<T>(_y) + static_cast<size_t>(_x) * static_cast<size_t>(cn);
        if (cn == 1) return alx::variant(static_cast<OutT>(p[0]));
        alx::varvec out;
        out.reserve(static_cast<size_t>(cn));
        for (int c = 0; c < cn; c++) out.push_back(alx::variant(static_cast<OutT>(p[c])));
        return alx::variant(std::move(out));
    }

    template <typename T>
    void write_pixel_typed(cv::Mat& _m, int _x, int _y, const std::vector<double>& _vals) {
        const int cn = _m.channels();
        T* p = _m.ptr<T>(_y) + static_cast<size_t>(_x) * static_cast<size_t>(cn);
        for (int c = 0; c < cn; c++) p[c] = cv::saturate_cast<T>(_vals[static_cast<size_t>(c)]);
    }

    void fn_get_pixel(fwrap& _fw) {
        guard("get_pixel", [&] {
            cv::Mat* m = image(_fw, 0, "get_pixel", "img");
            std::int64_t x = integer(_fw, 1, "get_pixel", "x");
            std::int64_t y = integer(_fw, 2, "get_pixel", "y");
            if (x < 0 || y < 0 || x >= m->cols || y >= m->rows)
                fail("get_pixel", "coordinate outside the image", error_type::ArgError);
            int ix = static_cast<int>(x);
            int iy = static_cast<int>(y);
            switch (m->depth()) {
            case CV_8U: _fw.freturn(read_pixel_typed<unsigned char, alx::int_64>(*m, ix, iy)); break;
            case CV_8S: _fw.freturn(read_pixel_typed<signed char, alx::int_64>(*m, ix, iy)); break;
            case CV_16U: _fw.freturn(read_pixel_typed<unsigned short, alx::int_64>(*m, ix, iy)); break;
            case CV_16S: _fw.freturn(read_pixel_typed<short, alx::int_64>(*m, ix, iy)); break;
            case CV_32S: _fw.freturn(read_pixel_typed<int, alx::int_64>(*m, ix, iy)); break;
            case CV_32F: _fw.freturn(read_pixel_typed<float, double>(*m, ix, iy)); break;
            case CV_64F: _fw.freturn(read_pixel_typed<double, double>(*m, ix, iy)); break;
            default: fail("get_pixel", "unsupported image depth");
            }
        });
    }

    void fn_set_pixel(fwrap& _fw) {
        guard("set_pixel", [&] {
            cv::Mat* m = image(_fw, 0, "set_pixel", "img");
            std::int64_t x = integer(_fw, 1, "set_pixel", "x");
            std::int64_t y = integer(_fw, 2, "set_pixel", "y");
            if (x < 0 || y < 0 || x >= m->cols || y >= m->rows)
                fail("set_pixel", "coordinate outside the image", error_type::ArgError);
            const int cn = m->channels();
            const alx::variant& v = req(_fw, 3, "set_pixel", "value");
            std::vector<double> vals;
            vals.reserve(static_cast<size_t>(cn));
            if (cn == 1) {
                vals.push_back(number(_fw, 3, "set_pixel", "value"));
            } else {
                if (!v.is<alx::varvec>())
                    fail("set_pixel", "'value' expected vec for multi-channel image", error_type::TypeError);
                const alx::varvec& list = v.to<alx::varvec>();
                if (static_cast<int>(list.size()) != cn)
                    fail("set_pixel", "'value' length must match channel count", error_type::ArgError);
                for (size_t i = 0; i < list.size(); i++) {
                    if (list[i].is<double>()) vals.push_back(list[i].to<double>());
                    else if (list[i].is<alx::int_64>()) vals.push_back(static_cast<double>(list[i].to<alx::int_64>()));
                    else fail("set_pixel", "'value' elements expected number", error_type::TypeError);
                }
            }
            int ix = static_cast<int>(x);
            int iy = static_cast<int>(y);
            switch (m->depth()) {
            case CV_8U: write_pixel_typed<unsigned char>(*m, ix, iy, vals); break;
            case CV_8S: write_pixel_typed<signed char>(*m, ix, iy, vals); break;
            case CV_16U: write_pixel_typed<unsigned short>(*m, ix, iy, vals); break;
            case CV_16S: write_pixel_typed<short>(*m, ix, iy, vals); break;
            case CV_32S: write_pixel_typed<int>(*m, ix, iy, vals); break;
            case CV_32F: write_pixel_typed<float>(*m, ix, iy, vals); break;
            case CV_64F: write_pixel_typed<double>(*m, ix, iy, vals); break;
            default: fail("set_pixel", "unsupported image depth");
            }
            _fw.freturn(_fw[0]);
        });
    }

    void return_point_or_null(fwrap& _fw, bool _ok, const cv::Point2d& _pt) {
        if (!_ok) {
            _fw.freturn(alx::variant());
            return;
        }
        alx::varvec out;
        out.reserve(2);
        out.push_back(alx::variant(_pt.x));
        out.push_back(alx::variant(_pt.y));
        _fw.freturn(alx::variant(std::move(out)));
    }

    int parse_flip_axis(fwrap& _fw, size_t _i) {
        alx::variant& axis_arg = req(_fw, _i, "flip", "axis");
        if (axis_arg.is<std::string>()) {
            const std::string& axis = axis_arg.to<std::string>();
            if (axis == "x") return 0;
            if (axis == "y") return 1;
            if (axis == "both") return -1;
            fail("flip", "axis must be x|y|both", error_type::ArgError);
        }
        std::int64_t code = integer(_fw, _i, "flip", "axis");
        if (code != 0 && code != 1 && code != -1)
            fail("flip", "axis must be 0|1|-1", error_type::ArgError);
        return static_cast<int>(code);
    }

    void fn_info(fwrap& _fw) {
        guard("info", [&] {
            alx::variant& v = req(_fw, 0, "info", "handle");
            if (v.is<alx::anyptr>()) {
                if (Trace* t = alx::anyptr_ex<Trace>::as(v.to<alx::anyptr>())) {
                    _fw.freturn(alx::variant(trace_info_map(*t)));
                    return;
                }
            }
            cv::Mat* m = image(_fw, 0, "info", "img");
            alx::varmap r;
            r["width"] = alx::variant(static_cast<alx::int_64>(m->cols));
            r["height"] = alx::variant(static_cast<alx::int_64>(m->rows));
            r["channels"] = alx::variant(static_cast<alx::int_64>(m->channels()));
            r["depth"] = alx::variant(std::string(depth_name(m->depth())));
            r["mat_type"] = alx::variant(type_name(m->type()));
            _fw.freturn(alx::variant(std::move(r)));
        });
    }

    void fn_version(fwrap& _fw) {
        guard("version", [&] { _fw.freturn(alx::variant(std::string(CV_VERSION))); });
    }

    // --- geometry ---
    void do_rotate(fwrap& _fw, Xform* _ctx, cv::Mat* _m, size_t _base) {
        int channels = _ctx ? _ctx->channels() : _m->channels();
        double angle = number(_fw, _base, "rotate", "angle");
        double norm = std::fmod(angle, 360.0);
        if (norm < 0.0) norm += 360.0;
        const double eps = 1e-9;

        if (norm < eps || std::fabs(norm - 360.0) < eps) {
            if (_ctx) _fw.freturn(alx::variant(true));
            else _fw.freturn(wrap(_m->clone()));
            return;
        }
        int ortho_code = -1;
        if (std::fabs(norm - 90.0) < eps) ortho_code = cv::ROTATE_90_CLOCKWISE;
        else if (std::fabs(norm - 180.0) < eps) ortho_code = cv::ROTATE_180;
        else if (std::fabs(norm - 270.0) < eps) ortho_code = cv::ROTATE_90_COUNTERCLOCKWISE;

        if (ortho_code >= 0) {
            if (_ctx) {
                _ctx->rotate_ortho(ortho_code);
                _fw.freturn(alx::variant(true));
            } else {
                cv::Mat out;
                cv::rotate(*_m, out, ortho_code);
                _fw.freturn(wrap(std::move(out)));
            }
            return;
        }
        cv::Scalar fill;
        if (_fw.size() > _base + 1)
            fill = color_of(integer(_fw, _base + 1, "rotate", "fill"), channels, "rotate", "fill");
        int interp = interp_of(text_or(_fw, _base + 2, "rotate", "interp", "linear"), "rotate");
        if (_ctx) {
            _ctx->rotate(angle, interp, fill);
            _fw.freturn(alx::variant(true));
        } else {
            int border = border_mode_of(text_or(_fw, _base + 3, "rotate", "border", "constant"), "rotate");
            _fw.freturn(wrap(Xform::rotate_mat(*_m, angle, interp, fill, border)));
        }
    }

    void fn_resize(fwrap& _fw) {
        guard("resize", [&] {
            cv::Mat* m = image(_fw, 0, "resize", "img");
            int w = dimension(_fw, 1, "resize", "width");
            int h = dimension(_fw, 2, "resize", "height");
            int interp = interp_of(text_or(_fw, 3, "resize", "interp", "linear"), "resize");
            cv::Mat out;
            cv::resize(*m, out, cv::Size(w, h), 0, 0, interp);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_crop(fwrap& _fw) {
        guard("crop", [&] {
            cv::Mat* m = image(_fw, 0, "crop", "img");
            std::int64_t x = integer(_fw, 1, "crop", "x");
            std::int64_t y = integer(_fw, 2, "crop", "y");
            std::int64_t w = integer(_fw, 3, "crop", "width");
            std::int64_t h = integer(_fw, 4, "crop", "height");
            if (x < 0 || y < 0 || w <= 0 || h <= 0 || x > m->cols - w || y > m->rows - h)
                fail("crop", "rectangle outside the image", error_type::ArgError);
            cv::Mat out =
                (*m)(cv::Rect(static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h)))
                    .clone();
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_rotate(fwrap& _fw) {
        guard("rotate", [&] {
            cv::Mat* m = image(_fw, 0, "rotate", "img");
            do_rotate(_fw, nullptr, m, 1);
        });
    }

    void fn_flip(fwrap& _fw) {
        guard("flip", [&] {
            cv::Mat* m = image(_fw, 0, "flip", "img");
            int code = parse_flip_axis(_fw, 1);
            cv::Mat out;
            cv::flip(*m, out, code);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_transpose(fwrap& _fw) {
        guard("transpose", [&] {
            cv::Mat* m = image(_fw, 0, "transpose", "img");
            cv::Mat out;
            cv::transpose(*m, out);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    bool is_homography_matrix_arg(const alx::variant& _v) {
        if (!_v.is<alx::varvec>()) return false;
        const alx::varvec& arr = _v.to<alx::varvec>();
        if (arr.size() == 9 && (arr[0].is<double>() || arr[0].is<alx::int_64>())) return true;
        if (arr.size() == 3 && arr[0].is<alx::varvec>() && arr[0].to<alx::varvec>().size() == 3) return true;
        return false;
    }

    cv::Matx33d parse_perspective_H(fwrap& _fw, size_t _idx, const char* _fn, size_t& _next_idx) {
        const alx::variant& first = req(_fw, _idx, _fn, "src_pts");
        cv::Matx33d H;
        if (is_homography_matrix_arg(first)) {
            const alx::varvec& arr = first.to<alx::varvec>();
            if (arr.size() == 9) {
                for (int r = 0; r < 3; r++)
                    for (int c = 0; c < 3; c++) H(r, c) = num_val(arr[static_cast<size_t>(r * 3 + c)], _fn, "matrix");
            } else {
                for (int r = 0; r < 3; r++) {
                    if (!arr[static_cast<size_t>(r)].is<alx::varvec>())
                        fail(_fn, "'matrix' expected 3x3 numeric vec", error_type::TypeError);
                    const alx::varvec& row = arr[static_cast<size_t>(r)].to<alx::varvec>();
                    if (row.size() != 3) fail(_fn, "'matrix' 3x3 rows must have 3 elements", error_type::ArgError);
                    for (int c = 0; c < 3; c++) H(r, c) = num_val(row[static_cast<size_t>(c)], _fn, "matrix");
                }
            }
            _next_idx = _idx + 1;
        } else {
            auto src = parse_points_2f(first, _fn, "src_pts", 4);
            auto dst = parse_points_2f(req(_fw, _idx + 1, _fn, "dst_pts"), _fn, "dst_pts", 4);
            if (src.size() != 4) fail(_fn, "'src_pts' must have exactly 4 points", error_type::ArgError);
            if (dst.size() != 4) fail(_fn, "'dst_pts' must have exactly 4 points", error_type::ArgError);
            cv::Mat hmat = cv::getPerspectiveTransform(src.data(), dst.data());
            for (int r = 0; r < 3; r++) {
                for (int c = 0; c < 3; c++) {
                    double v = hmat.at<double>(r, c);
                    if (!std::isfinite(v)) fail(_fn, "degenerate perspective transform", error_type::ArgError);
                    H(r, c) = v;
                }
            }
            _next_idx = _idx + 2;
        }
        if (std::fabs(cv::determinant(H)) < 1e-12)
            fail(_fn, "singular perspective transform", error_type::ArgError);
        return H;
    }

    void fn_warp_perspective(fwrap& _fw) {
        guard("warp_perspective", [&] {
            cv::Mat* m = image(_fw, 0, "warp_perspective", "img");
            size_t next = 0;
            cv::Matx33d H = parse_perspective_H(_fw, 1, "warp_perspective", next);
            int w = dimension(_fw, next, "warp_perspective", "width");
            int h = dimension(_fw, next + 1, "warp_perspective", "height");
            cv::Scalar fill = color_of(integer_or(_fw, next + 2, "warp_perspective", "fill", 0), m->channels(),
                                       "warp_perspective", "fill");
            int interp = interp_of(text_or(_fw, next + 3, "warp_perspective", "interp", "linear"), "warp_perspective");
            int border =
                border_mode_of(text_or(_fw, next + 4, "warp_perspective", "border", "constant"), "warp_perspective");
            cv::Mat out;
            cv::warpPerspective(*m, out, H, cv::Size(w, h), interp, border, fill);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    cv::Matx33d parse_affine_M(fwrap& _fw, size_t _i, const char* _fn) {
        const alx::variant& v = req(_fw, _i, _fn, "matrix");
        if (!v.is<alx::varvec>()) fail(_fn, "'matrix' expected vec of 6 numbers or 2x3 vec", error_type::TypeError);
        const alx::varvec& arr = v.to<alx::varvec>();
        double vals[6] = {};
        if (arr.size() == 6) {
            for (size_t k = 0; k < 6; k++) vals[k] = num_val(arr[k], _fn, "matrix");
        } else if (arr.size() == 2 && arr[0].is<alx::varvec>() && arr[1].is<alx::varvec>()) {
            const alx::varvec& r0 = arr[0].to<alx::varvec>();
            const alx::varvec& r1 = arr[1].to<alx::varvec>();
            if (r0.size() != 3 || r1.size() != 3)
                fail(_fn, "'matrix' 2x3 rows must each have 3 elements", error_type::ArgError);
            for (size_t k = 0; k < 3; k++) {
                vals[k] = num_val(r0[k], _fn, "matrix");
                vals[k + 3] = num_val(r1[k], _fn, "matrix");
            }
        } else {
            fail(_fn, "'matrix' must have 6 elements or be 2x3", error_type::ArgError);
        }
        return cv::Matx33d(vals[0], vals[1], vals[2], vals[3], vals[4], vals[5], 0.0, 0.0, 1.0);
    }

    void fn_get_affine_transform(fwrap& _fw) {
        guard("get_affine_transform", [&] {
            std::vector<cv::Point2f> src =
                parse_points_2f(req(_fw, 0, "get_affine_transform", "src"), "get_affine_transform", "src", 3);
            std::vector<cv::Point2f> dst =
                parse_points_2f(req(_fw, 1, "get_affine_transform", "dst"), "get_affine_transform", "dst", 3);
            if (src.size() != 3 || dst.size() != 3)
                fail("get_affine_transform", "expected exactly 3 source and 3 destination points", error_type::ArgError);
            double cross = static_cast<double>(src[1].x - src[0].x) * (src[2].y - src[0].y) -
                           static_cast<double>(src[1].y - src[0].y) * (src[2].x - src[0].x);
            if (std::fabs(cross) < 1e-9)
                fail("get_affine_transform", "source points are collinear", error_type::ArgError);
            cv::Mat m = cv::getAffineTransform(src.data(), dst.data());
            alx::varvec out;
            out.reserve(6);
            for (int r = 0; r < 2; r++)
                for (int c = 0; c < 3; c++) out.push_back(alx::variant(m.at<double>(r, c)));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_warp_affine(fwrap& _fw) {
        guard("warp_affine", [&] {
            cv::Mat* m = image(_fw, 0, "warp_affine", "img");
            cv::Matx33d M = parse_affine_M(_fw, 1, "warp_affine");
            int w = dimension(_fw, 2, "warp_affine", "width");
            int h = dimension(_fw, 3, "warp_affine", "height");
            cv::Scalar fill =
                color_of(integer_or(_fw, 4, "warp_affine", "fill", 0), m->channels(), "warp_affine", "fill");
            int interp = interp_of(text_or(_fw, 5, "warp_affine", "interp", "linear"), "warp_affine");
            int border = border_mode_of(text_or(_fw, 6, "warp_affine", "border", "constant"), "warp_affine");
            cv::Matx23d M23(M(0, 0), M(0, 1), M(0, 2), M(1, 0), M(1, 1), M(1, 2));
            cv::Mat out;
            cv::warpAffine(*m, out, M23, cv::Size(w, h), interp, border, fill);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_remap(fwrap& _fw) {
        guard("remap", [&] {
            cv::Mat* m = image(_fw, 0, "remap", "img");
            cv::Mat* mx = image(_fw, 1, "remap", "map_x");
            cv::Mat* my = image(_fw, 2, "remap", "map_y");
            if (mx->type() != CV_32FC1 || my->type() != CV_32FC1)
                fail("remap", "'map_x' and 'map_y' must be 32f single-channel", error_type::ArgError);
            if (mx->size() != my->size())
                fail("remap", "'map_x' and 'map_y' must have the same size", error_type::ArgError);
            int interp = interp_of(text_or(_fw, 3, "remap", "interp", "linear"), "remap");
            int border = border_mode_of(text_or(_fw, 4, "remap", "border", "constant"), "remap");
            cv::Scalar fill = color_of(integer_or(_fw, 5, "remap", "fill", 0), m->channels(), "remap", "fill");
            cv::Mat out;
            cv::remap(*m, out, *mx, *my, interp, border, fill);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_warp_polar(fwrap& _fw) {
        guard("warp_polar", [&] {
            cv::Mat* m = image(_fw, 0, "warp_polar", "img");
            double cx = number(_fw, 1, "warp_polar", "cx");
            double cy = number(_fw, 2, "warp_polar", "cy");
            double max_r = number(_fw, 3, "warp_polar", "max_radius");
            if (!std::isfinite(cx) || !std::isfinite(cy) || !std::isfinite(max_r) || max_r <= 0.0)
                fail("warp_polar", "invalid center or max_radius", error_type::ArgError);
            std::int64_t w = integer_or(_fw, 4, "warp_polar", "width", 0);
            std::int64_t h = integer_or(_fw, 5, "warp_polar", "height", 0);
            if (w < 0 || h < 0 || w > INT_MAX || h > INT_MAX)
                fail("warp_polar", "'width'/'height' out of range", error_type::ArgError);
            const char* mode_s = text_or(_fw, 6, "warp_polar", "mode", "linear");
            int flags = 0;
            if (std::strcmp(mode_s, "linear") == 0)
                flags = cv::WARP_POLAR_LINEAR;
            else if (std::strcmp(mode_s, "log") == 0)
                flags = cv::WARP_POLAR_LOG;
            else
                fail("warp_polar", std::string("unknown mode '") + mode_s + "'", error_type::ArgError);
            if (boolean_or(_fw, 7, "warp_polar", "inverse", false)) flags |= cv::WARP_INVERSE_MAP;
            flags |= interp_of(text_or(_fw, 8, "warp_polar", "interp", "linear"), "warp_polar");
            cv::Mat out;
            cv::warpPolar(*m, out, cv::Size(static_cast<int>(w), static_cast<int>(h)),
                          cv::Point2f(static_cast<float>(cx), static_cast<float>(cy)), max_r, flags);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_copy_make_border(fwrap& _fw) {
        guard("copy_make_border", [&] {
            cv::Mat* m = image(_fw, 0, "copy_make_border", "img");
            std::int64_t top = integer(_fw, 1, "copy_make_border", "top");
            std::int64_t bottom = integer(_fw, 2, "copy_make_border", "bottom");
            std::int64_t left = integer(_fw, 3, "copy_make_border", "left");
            std::int64_t right = integer(_fw, 4, "copy_make_border", "right");
            if (top < 0 || bottom < 0 || left < 0 || right < 0 || top > INT_MAX || bottom > INT_MAX || left > INT_MAX ||
                right > INT_MAX)
                fail("copy_make_border", "border widths must be non-negative", error_type::ArgError);
            int border = border_mode_of(text_or(_fw, 5, "copy_make_border", "border", "constant"), "copy_make_border");
            cv::Scalar fill =
                color_of(integer_or(_fw, 6, "copy_make_border", "fill", 0), m->channels(), "copy_make_border", "fill");
            cv::Mat out;
            cv::copyMakeBorder(*m, out, static_cast<int>(top), static_cast<int>(bottom), static_cast<int>(left),
                               static_cast<int>(right), border, fill);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    std::vector<cv::Mat> parse_image_list(fwrap& _fw, size_t _i, const char* _fn, const char* _name) {
        const alx::variant& v = req(_fw, _i, _fn, _name);
        if (!v.is<alx::varvec>()) fail(_fn, std::string("'") + _name + "' expected vec of images", error_type::TypeError);
        const alx::varvec& arr = v.to<alx::varvec>();
        if (arr.empty()) fail(_fn, std::string("'") + _name + "' must not be empty", error_type::ArgError);
        std::vector<cv::Mat> imgs;
        imgs.reserve(arr.size());
        for (const alx::variant& elem : arr) {
            if (!elem.is<alx::anyptr>())
                fail(_fn, std::string("'") + _name + "' element expected image handle", error_type::TypeError);
            cv::Mat* m = alx::anyptr_ex<cv::Mat>::as(elem.to<alx::anyptr>());
            if (!m) fail(_fn, std::string("'") + _name + "' element is not a cv image handle", error_type::TypeError);
            if (m->empty()) fail(_fn, std::string("'") + _name + "' contains an empty image", error_type::ArgError);
            imgs.push_back(*m);
        }
        return imgs;
    }

    void fn_hconcat(fwrap& _fw) {
        guard("hconcat", [&] {
            std::vector<cv::Mat> imgs = parse_image_list(_fw, 0, "hconcat", "images");
            for (size_t i = 1; i < imgs.size(); i++) {
                if (imgs[i].rows != imgs[0].rows || imgs[i].type() != imgs[0].type())
                    fail("hconcat", "all images must share height and type", error_type::ArgError);
            }
            cv::Mat out;
            cv::hconcat(imgs, out);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_vconcat(fwrap& _fw) {
        guard("vconcat", [&] {
            std::vector<cv::Mat> imgs = parse_image_list(_fw, 0, "vconcat", "images");
            for (size_t i = 1; i < imgs.size(); i++) {
                if (imgs[i].cols != imgs[0].cols || imgs[i].type() != imgs[0].type())
                    fail("vconcat", "all images must share width and type", error_type::ArgError);
            }
            cv::Mat out;
            cv::vconcat(imgs, out);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_paste(fwrap& _fw) {
        guard("paste", [&] {
            cv::Mat* dst = image(_fw, 0, "paste", "dst");
            cv::Mat* src = image(_fw, 1, "paste", "src");
            std::int64_t x = integer(_fw, 2, "paste", "x");
            std::int64_t y = integer(_fw, 3, "paste", "y");
            if (dst->type() != src->type())
                fail("paste", "'dst' and 'src' must have the same type", error_type::ArgError);
            if (x < 0 || y < 0 || x + src->cols > dst->cols || y + src->rows > dst->rows)
                fail("paste", "source region out of destination bounds", error_type::ArgError);
            cv::Mat* mask = nullptr;
            if (_fw.size() > 4 && !_fw[4].null()) {
                mask = image(_fw, 4, "paste", "mask");
                require_8uc1(*mask, "paste", "mask");
                if (mask->size() != src->size())
                    fail("paste", "'mask' size must match 'src'", error_type::ArgError);
            }
            cv::Mat out = dst->clone();
            cv::Mat roi = out(cv::Rect(static_cast<int>(x), static_cast<int>(y), src->cols, src->rows));
            if (mask) src->copyTo(roi, *mask);
            else src->copyTo(roi);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_get_perspective_transform(fwrap& _fw) {
        guard("get_perspective_transform", [&] {
            std::vector<cv::Point2f> src =
                parse_points_2f(req(_fw, 0, "get_perspective_transform", "src"), "get_perspective_transform", "src", 4);
            std::vector<cv::Point2f> dst =
                parse_points_2f(req(_fw, 1, "get_perspective_transform", "dst"), "get_perspective_transform", "dst", 4);
            if (src.size() != 4 || dst.size() != 4)
                fail("get_perspective_transform", "expected exactly 4 source and 4 destination points",
                     error_type::ArgError);
            cv::Mat h = cv::getPerspectiveTransform(src.data(), dst.data());
            alx::varvec out;
            out.reserve(9);
            for (int r = 0; r < 3; r++)
                for (int c = 0; c < 3; c++) out.push_back(alx::variant(h.at<double>(r, c)));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_transform_points(fwrap& _fw) {
        guard("transform_points", [&] {
            std::vector<cv::Point2f> pts =
                parse_points_2f(req(_fw, 0, "transform_points", "points"), "transform_points", "points", 1);
            cv::Matx33d m33 = parse_affine_M(_fw, 1, "transform_points");
            cv::Matx23d m23(m33(0, 0), m33(0, 1), m33(0, 2), m33(1, 0), m33(1, 1), m33(1, 2));
            std::vector<cv::Point2f> dst;
            cv::transform(pts, dst, m23);
            alx::varvec out;
            out.reserve(dst.size());
            for (const cv::Point2f& p : dst) {
                alx::varvec xy;
                xy.reserve(2);
                xy.push_back(alx::variant(static_cast<double>(p.x)));
                xy.push_back(alx::variant(static_cast<double>(p.y)));
                out.push_back(alx::variant(std::move(xy)));
            }
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_perspective_transform(fwrap& _fw) {
        guard("perspective_transform", [&] {
            std::vector<cv::Point2f> pts =
                parse_points_2f(req(_fw, 0, "perspective_transform", "points"), "perspective_transform", "points", 1);
            size_t next_idx = 0;
            cv::Matx33d h = parse_perspective_H(_fw, 1, "perspective_transform", next_idx);
            std::vector<cv::Point2f> dst;
            cv::perspectiveTransform(pts, dst, h);
            alx::varvec out;
            out.reserve(dst.size());
            for (const cv::Point2f& p : dst) {
                alx::varvec xy;
                xy.reserve(2);
                xy.push_back(alx::variant(static_cast<double>(p.x)));
                xy.push_back(alx::variant(static_cast<double>(p.y)));
                out.push_back(alx::variant(std::move(xy)));
            }
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    // --- trace & xform area ---
    void fn_map_point(fwrap& _fw) {
        guard("map_point", [&] {
            const Trace* tr = trace_arg(_fw, 0, "map_point", "trace");
            double x = number(_fw, 1, "map_point", "x");
            double y = number(_fw, 2, "map_point", "y");
            cv::Point2d pt;
            return_point_or_null(_fw, tr->map_point(x, y, pt), pt);
        });
    }

    void fn_inv_map_point(fwrap& _fw) {
        guard("inv_map_point", [&] {
            const Trace* tr = trace_arg(_fw, 0, "inv_map_point", "trace");
            double x = number(_fw, 1, "inv_map_point", "x");
            double y = number(_fw, 2, "inv_map_point", "y");
            cv::Point2d pt;
            return_point_or_null(_fw, tr->inv_map_point(x, y, pt), pt);
        });
    }

    void fn_xform_resize(fwrap& _fw) {
        guard("resize", [&] {
            Xform* ctx = xform_ctx(_fw, "resize");
            int w = dimension(_fw, 0, "resize", "width");
            int h = dimension(_fw, 1, "resize", "height");
            int interp = interp_of(text_or(_fw, 2, "resize", "interp", "linear"), "resize");
            ctx->resize(cv::Size(w, h), interp);
            _fw.freturn(alx::variant(true));
        });
    }

    void fn_xform_crop(fwrap& _fw) {
        guard("crop", [&] {
            Xform* ctx = xform_ctx(_fw, "crop");
            std::int64_t x = integer(_fw, 0, "crop", "x");
            std::int64_t y = integer(_fw, 1, "crop", "y");
            std::int64_t w = integer(_fw, 2, "crop", "width");
            std::int64_t h = integer(_fw, 3, "crop", "height");
            if (x < 0 || y < 0 || w <= 0 || h <= 0 || x > ctx->cols() - w || y > ctx->rows() - h)
                fail("crop", "rectangle outside the image", error_type::ArgError);
            ctx->crop(cv::Rect(static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h)));
            _fw.freturn(alx::variant(true));
        });
    }

    void fn_xform_rotate(fwrap& _fw) {
        guard("rotate", [&] {
            Xform* ctx = xform_ctx(_fw, "rotate");
            do_rotate(_fw, ctx, nullptr, 0);
        });
    }

    void fn_xform_flip(fwrap& _fw) {
        guard("flip", [&] {
            Xform* ctx = xform_ctx(_fw, "flip");
            ctx->flip(parse_flip_axis(_fw, 0));
            _fw.freturn(alx::variant(true));
        });
    }

    void fn_xform_transpose(fwrap& _fw) {
        guard("transpose", [&] {
            xform_ctx(_fw, "transpose")->transpose();
            _fw.freturn(alx::variant(true));
        });
    }

    void fn_xform_affine(fwrap& _fw) {
        guard("affine", [&] {
            Xform* ctx = xform_ctx(_fw, "affine");
            cv::Matx33d M = parse_affine_M(_fw, 0, "affine");
            int w = dimension(_fw, 1, "affine", "width");
            int h = dimension(_fw, 2, "affine", "height");
            cv::Scalar fill = color_of(integer_or(_fw, 3, "affine", "fill", 0), ctx->channels(), "affine", "fill");
            int interp = interp_of(text_or(_fw, 4, "affine", "interp", "linear"), "affine");
            ctx->affine(M, cv::Size(w, h), interp, fill);
            _fw.freturn(alx::variant(true));
        });
    }

    void fn_xform_perspective(fwrap& _fw) {
        guard("perspective", [&] {
            Xform* ctx = xform_ctx(_fw, "perspective");
            size_t next = 0;
            cv::Matx33d H = parse_perspective_H(_fw, 0, "perspective", next);
            int w = dimension(_fw, next, "perspective", "width");
            int h = dimension(_fw, next + 1, "perspective", "height");
            cv::Scalar fill =
                color_of(integer_or(_fw, next + 2, "perspective", "fill", 0), ctx->channels(), "perspective", "fill");
            int interp = interp_of(text_or(_fw, next + 3, "perspective", "interp", "linear"), "perspective");
            ctx->perspective(H, cv::Size(w, h), interp, fill);
            _fw.freturn(alx::variant(true));
        });
    }

    void fn_xform_info(fwrap& _fw) {
        guard("info", [&] {
            Xform* ctx = xform_ctx(_fw, "info");
            alx::varmap r = trace_info_map(ctx->trace());
            r["pending"] = alx::variant(ctx->is_pending());
            _fw.freturn(alx::variant(std::move(r)));
        });
    }

    void fn_xform_map_point(fwrap& _fw) {
        guard("map_point", [&] {
            Xform* ctx = xform_ctx(_fw, "map_point");
            double x = number(_fw, 0, "map_point", "x");
            double y = number(_fw, 1, "map_point", "y");
            cv::Point2d pt;
            return_point_or_null(_fw, ctx->trace().map_point(x, y, pt), pt);
        });
    }

    void fn_xform_inv_map_point(fwrap& _fw) {
        guard("inv_map_point", [&] {
            Xform* ctx = xform_ctx(_fw, "inv_map_point");
            double x = number(_fw, 0, "inv_map_point", "x");
            double y = number(_fw, 1, "inv_map_point", "y");
            cv::Point2d pt;
            return_point_or_null(_fw, ctx->trace().inv_map_point(x, y, pt), pt);
        });
    }

    void fn_xform_commit(fwrap& _fw) {
        guard("commit", [&] {
            Xform* ctx = xform_ctx(_fw, "commit");
            _fw.freturn(wrap(ctx->commit()));
        });
    }

    void fn_xform_trace(fwrap& _fw) {
        guard("trace", [&] {
            Xform* ctx = xform_ctx(_fw, "trace");
            _fw.freturn(wrap_trace(ctx->trace()));
        });
    }

    void fn_xform_apply(fwrap& _fw) {
        guard("apply", [&] {
            Xform* ctx = xform_ctx(_fw, "apply");
            cv::Mat* m = image(_fw, 0, "apply", "img");
            _fw.freturn(wrap(ctx->apply_to(*m)));
        });
    }

    void fn_xform_reset(fwrap& _fw) {
        guard("reset", [&] {
            Xform* ctx = xform_ctx(_fw, "reset");
            if (_fw.size() > 0) {
                cv::Mat* m = image(_fw, 0, "reset", "img");
                ctx->reset(*m);
            } else {
                ctx->reset_coord();
            }
            _fw.freturn(alx::variant(true));
        });
    }

    void fn_xform(fwrap& _fw) {
        guard("xform", [&] {
            const std::string& key = text(_fw, 0, "xform", "key");
            if (key.empty()) fail("xform", "'key' must not be empty", error_type::ArgError);
            cv::Mat* m = image(_fw, 1, "xform", "img");
            if (!_fw.wrap<Xform>(new Xform(*m), key,
                                 {
                                     {"resize", fn_xform_resize},
                                     {"crop", fn_xform_crop},
                                     {"rotate", fn_xform_rotate},
                                     {"flip", fn_xform_flip},
                                     {"transpose", fn_xform_transpose},
                                     {"affine", fn_xform_affine},
                                     {"perspective", fn_xform_perspective},
                                     {"commit", fn_xform_commit},
                                     {"trace", fn_xform_trace},
                                     {"apply", fn_xform_apply},
                                     {"reset", fn_xform_reset},
                                     {"info", fn_xform_info},
                                     {"map_point", fn_xform_map_point},
                                     {"inv_map_point", fn_xform_inv_map_point},
                                 }))
                fail("xform", "area '" + key + "' already exists", error_type::ArgError);
            _fw.freturn(alx::variant(true));
        });
    }

    // --- color and threshold ---
    void fn_cvt_color(fwrap& _fw) {
        guard("cvt_color", [&] {
            cv::Mat* m = image(_fw, 0, "cvt_color", "img");
            int code = cvt_of(text(_fw, 1, "cvt_color", "code"), "cvt_color");
            cv::Mat out;
            cv::cvtColor(*m, out, code);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_threshold(fwrap& _fw) {
        guard("threshold", [&] {
            cv::Mat* m = image(_fw, 0, "threshold", "img");
            double thresh = number(_fw, 1, "threshold", "thresh");
            double maxval = number(_fw, 2, "threshold", "maxval");
            int type = thresh_of(text_or(_fw, 3, "threshold", "type", "binary"), "threshold");
            bool with_thresh = boolean_or(_fw, 4, "threshold", "with_thresh", false);
            cv::Mat out;
            double actual = cv::threshold(*m, out, thresh, maxval, type);
            if (!with_thresh) {
                _fw.freturn(wrap(std::move(out)));
                return;
            }
            alx::varmap res;
            res["image"] = wrap(std::move(out));
            res["thresh"] = alx::variant(actual);
            _fw.freturn(alx::variant(std::move(res)));
        });
    }

    void fn_split(fwrap& _fw) {
        guard("split", [&] {
            cv::Mat* m = image(_fw, 0, "split", "img");
            std::vector<cv::Mat> ch;
            cv::split(*m, ch);
            alx::varvec out;
            out.reserve(ch.size());
            for (auto& c : ch) out.push_back(wrap(std::move(c)));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_merge(fwrap& _fw) {
        guard("merge", [&] {
            alx::variant& v = req(_fw, 0, "merge", "images");
            if (!v.is<alx::varvec>())
                fail("merge", "'images' expected vec", error_type::TypeError);
            const alx::varvec& list = v.to<alx::varvec>();
            if (list.empty()) fail("merge", "empty list", error_type::ArgError);
            std::vector<cv::Mat> mats;
            mats.reserve(list.size());
            for (size_t i = 0; i < list.size(); i++) {
                const alx::variant& e = list[i];
                if (!e.is<alx::anyptr>())
                    fail("merge", "element " + std::to_string(i) + " is not an image handle", error_type::TypeError);
                cv::Mat* p = alx::anyptr_ex<cv::Mat>::as(e.to<alx::anyptr>());
                if (!p || p->empty())
                    fail("merge", "element " + std::to_string(i) + " is not a cv image handle", error_type::TypeError);
                mats.push_back(*p);
            }
            cv::Mat out;
            cv::merge(mats, out);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_convert(fwrap& _fw) {
        guard("convert", [&] {
            cv::Mat* m = image(_fw, 0, "convert", "img");
            int type = type_of(text(_fw, 1, "convert", "type"), "convert");
            if (CV_MAT_CN(type) != m->channels())
                fail("convert", "channel count must match the input; use cvt_color or split/merge",
                     error_type::ArgError);
            double scale = number_or(_fw, 2, "convert", "scale", 1.0);
            double offset = number_or(_fw, 3, "convert", "offset", 0.0);
            cv::Mat out;
            m->convertTo(out, type, scale, offset);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    cv::Scalar parse_bound(fwrap& _fw, size_t _i, int _channels, const char* _fn, const char* _name) {
        if (_channels > 4)
            fail(_fn, "in_range supports at most 4 channels", error_type::ArgError);
        const alx::variant& v = req(_fw, _i, _fn, _name);
        if (_channels == 1) {
            if (v.is<alx::varvec>()) {
                const alx::varvec& arr = v.to<alx::varvec>();
                if (arr.size() != 1)
                    fail(_fn, std::string("'") + _name + "' expected scalar or 1-element vec", error_type::ArgError);
                return cv::Scalar(num_val(arr[0], _fn, _name));
            }
            return cv::Scalar(num_val(v, _fn, _name));
        }
        if (!v.is<alx::varvec>())
            fail(_fn, std::string("'") + _name + "' expected vec of length " + std::to_string(_channels),
                 error_type::TypeError);
        const alx::varvec& arr = v.to<alx::varvec>();
        if (static_cast<int>(arr.size()) != _channels)
            fail(_fn, std::string("'") + _name + "' length must match image channels (" + std::to_string(_channels) + ")",
                 error_type::ArgError);
        cv::Scalar s(0, 0, 0, 0);
        for (int k = 0; k < _channels; k++) s[k] = num_val(arr[k], _fn, _name);
        return s;
    }

    void fn_in_range(fwrap& _fw) {
        guard("in_range", [&] {
            cv::Mat* m = image(_fw, 0, "in_range", "img");
            cv::Scalar lower = parse_bound(_fw, 1, m->channels(), "in_range", "lower");
            cv::Scalar upper = parse_bound(_fw, 2, m->channels(), "in_range", "upper");
            cv::Mat out;
            cv::inRange(*m, lower, upper, out);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_adaptive_threshold(fwrap& _fw) {
        guard("adaptive_threshold", [&] {
            cv::Mat* m = image(_fw, 0, "adaptive_threshold", "img");
            if (m->type() != CV_8UC1)
                fail("adaptive_threshold", "'img' must be 8u single-channel", error_type::ArgError);
            double maxval = number(_fw, 1, "adaptive_threshold", "maxval");
            if (!std::isfinite(maxval))
                fail("adaptive_threshold", "'maxval' must be finite", error_type::ArgError);
            int block_size = positive_int(_fw, 2, "adaptive_threshold", "block_size");
            if (block_size < 3 || (block_size & 1) == 0)
                fail("adaptive_threshold", "'block_size' must be an odd integer >= 3", error_type::ArgError);
            double c = number(_fw, 3, "adaptive_threshold", "c");
            if (!std::isfinite(c))
                fail("adaptive_threshold", "'c' must be finite", error_type::ArgError);

            const char* mstr = text_or(_fw, 4, "adaptive_threshold", "method", "gaussian");
            int method = 0;
            if (std::strcmp(mstr, "mean") == 0) method = cv::ADAPTIVE_THRESH_MEAN_C;
            else if (std::strcmp(mstr, "gaussian") == 0) method = cv::ADAPTIVE_THRESH_GAUSSIAN_C;
            else fail("adaptive_threshold", std::string("unknown method '") + mstr + "'", error_type::ArgError);

            const char* tstr = text_or(_fw, 5, "adaptive_threshold", "type", "binary");
            int ttype = 0;
            if (std::strcmp(tstr, "binary") == 0) ttype = cv::THRESH_BINARY;
            else if (std::strcmp(tstr, "binary_inv") == 0) ttype = cv::THRESH_BINARY_INV;
            else fail("adaptive_threshold", std::string("unknown type '") + tstr + "'", error_type::ArgError);

            cv::Mat out;
            cv::adaptiveThreshold(*m, out, maxval, method, ttype, block_size, c);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_clahe(fwrap& _fw) {
        guard("clahe", [&] {
            cv::Mat* m = image(_fw, 0, "clahe", "img");
            if (m->type() != CV_8UC1 && m->type() != CV_16UC1)
                fail("clahe", "'img' must be 8u or 16u single-channel", error_type::ArgError);
            double clip_limit = number_or(_fw, 1, "clahe", "clip_limit", 2.0);
            if (!std::isfinite(clip_limit) || clip_limit <= 0.0)
                fail("clahe", "'clip_limit' must be > 0", error_type::ArgError);

            cv::Size grid(8, 8);
            if (_fw.size() > 2) {
                const alx::variant& g = _fw[2];
                if (g.is<alx::int_64>()) {
                    int k = positive_int(_fw, 2, "clahe", "tile_grid");
                    grid = cv::Size(k, k);
                } else if (g.is<alx::varvec>()) {
                    const alx::varvec& arr = g.to<alx::varvec>();
                    if (arr.size() != 2)
                        fail("clahe", "'tile_grid' must be int or [kx, ky]", error_type::ArgError);
                    if (!arr[0].is<alx::int_64>() || !arr[1].is<alx::int_64>())
                        fail("clahe", "'tile_grid' elements expected int", error_type::TypeError);
                    std::int64_t kx = arr[0].to<alx::int_64>();
                    std::int64_t ky = arr[1].to<alx::int_64>();
                    if (kx <= 0 || kx > INT_MAX || ky <= 0 || ky > INT_MAX)
                        fail("clahe", "'tile_grid' dimensions must be positive", error_type::ArgError);
                    grid = cv::Size(static_cast<int>(kx), static_cast<int>(ky));
                } else {
                    fail("clahe", "'tile_grid' expected int or [kx, ky]", error_type::TypeError);
                }
            }

            cv::Mat out;
            cv::Ptr<cv::CLAHE> clahe = cv::createCLAHE(clip_limit, grid);
            clahe->apply(*m, out);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_lut(fwrap& _fw) {
        guard("lut", [&] {
            cv::Mat* m = image(_fw, 0, "lut", "img");
            if (m->depth() != CV_8U) fail("lut", "'img' must have 8u depth", error_type::ArgError);
            const alx::variant& tv = req(_fw, 1, "lut", "table");
            cv::Mat lut_mat;
            if (tv.is<alx::anyptr>()) {
                cv::Mat* tm = image(_fw, 1, "lut", "table");
                if (tm->depth() != CV_8U || tm->total() != 256)
                    fail("lut", "'table' mat must be 8u with 256 elements", error_type::ArgError);
                if (tm->channels() != 1 && tm->channels() != m->channels())
                    fail("lut", "'table' channels must be 1 or match image channels", error_type::ArgError);
                lut_mat = *tm;
            } else if (tv.is<alx::varvec>()) {
                const alx::varvec& arr = tv.to<alx::varvec>();
                if (arr.size() != 256) fail("lut", "'table' vec must have 256 elements", error_type::ArgError);
                lut_mat.create(1, 256, CV_8UC1);
                alx::uint_8* p = lut_mat.ptr<alx::uint_8>(0);
                for (int i = 0; i < 256; i++) {
                    double v = num_val(arr[static_cast<size_t>(i)], "lut", "table");
                    if (v < 0.0 || v > 255.0) fail("lut", "'table' values must be in [0, 255]", error_type::ArgError);
                    p[i] = static_cast<alx::uint_8>(std::lround(v));
                }
            } else {
                fail("lut", "'table' expected 256-element vec or 8u image", error_type::TypeError);
            }
            cv::Mat out;
            cv::LUT(*m, lut_mat, out);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_equalize_hist(fwrap& _fw) {
        guard("equalize_hist", [&] {
            cv::Mat* m = image(_fw, 0, "equalize_hist", "img");
            require_8uc1(*m, "equalize_hist", "img");
            cv::Mat out;
            cv::equalizeHist(*m, out);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    int colormap_of(const char* _s, const char* _fn) {
        if (std::strcmp(_s, "turbo") == 0) return cv::COLORMAP_TURBO;
        if (std::strcmp(_s, "jet") == 0) return cv::COLORMAP_JET;
        if (std::strcmp(_s, "viridis") == 0) return cv::COLORMAP_VIRIDIS;
        if (std::strcmp(_s, "inferno") == 0) return cv::COLORMAP_INFERNO;
        if (std::strcmp(_s, "plasma") == 0) return cv::COLORMAP_PLASMA;
        if (std::strcmp(_s, "magma") == 0) return cv::COLORMAP_MAGMA;
        if (std::strcmp(_s, "hot") == 0) return cv::COLORMAP_HOT;
        if (std::strcmp(_s, "cool") == 0) return cv::COLORMAP_COOL;
        if (std::strcmp(_s, "rainbow") == 0) return cv::COLORMAP_RAINBOW;
        if (std::strcmp(_s, "bone") == 0) return cv::COLORMAP_BONE;
        if (std::strcmp(_s, "ocean") == 0) return cv::COLORMAP_OCEAN;
        if (std::strcmp(_s, "hsv") == 0) return cv::COLORMAP_HSV;
        if (std::strcmp(_s, "parula") == 0) return cv::COLORMAP_PARULA;
        if (std::strcmp(_s, "twilight") == 0) return cv::COLORMAP_TWILIGHT;
        fail(_fn, std::string("unknown colormap '") + _s + "'", error_type::ArgError);
    }

    void fn_apply_colormap(fwrap& _fw) {
        guard("apply_colormap", [&] {
            cv::Mat* m = image(_fw, 0, "apply_colormap", "img");
            if (m->depth() != CV_8U || (m->channels() != 1 && m->channels() != 3))
                fail("apply_colormap", "'img' must be 8u 1- or 3-channel", error_type::ArgError);
            int cmap = colormap_of(text_or(_fw, 1, "apply_colormap", "colormap", "turbo"), "apply_colormap");
            cv::Mat out;
            cv::applyColorMap(*m, out, cmap);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    // --- filters ---
    void fn_blur(fwrap& _fw) {
        guard("blur", [&] {
            cv::Mat* m = image(_fw, 0, "blur", "img");
            cv::Size sz = ksize_of(_fw, 1, "blur", false, false);
            cv::Mat out;
            cv::blur(*m, out, sz);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_gaussian_blur(fwrap& _fw) {
        guard("gaussian_blur", [&] {
            cv::Mat* m = image(_fw, 0, "gaussian_blur", "img");
            cv::Size sz = ksize_of(_fw, 1, "gaussian_blur", true, true);
            std::pair<double, double> sig = sigma_or(_fw, 2, "gaussian_blur");
            double sx = sig.first;
            double sy = sig.second;
            double eff_sy = (sy > 0.0) ? sy : sx;
            if ((sz.width == 0 && sx <= 0.0) || (sz.height == 0 && eff_sy <= 0.0))
                fail("gaussian_blur", "ksize 0 requires sigma > 0", error_type::ArgError);
            cv::Mat out;
            cv::GaussianBlur(*m, out, sz, sx, sy);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_median_blur(fwrap& _fw) {
        guard("median_blur", [&] {
            cv::Mat* m = image(_fw, 0, "median_blur", "img");
            std::int64_t k = integer(_fw, 1, "median_blur", "ksize");
            if (k < 3 || k > INT_MAX || k % 2 == 0)
                fail("median_blur", "ksize must be an odd number >= 3", error_type::ArgError);
            cv::Mat out;
            cv::medianBlur(*m, out, static_cast<int>(k));
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_bilateral(fwrap& _fw) {
        guard("bilateral", [&] {
            cv::Mat* m = image(_fw, 0, "bilateral", "img");
            int d = static_cast<int>(integer(_fw, 1, "bilateral", "d"));
            double sigma_color = number(_fw, 2, "bilateral", "sigma_color");
            double sigma_space = number(_fw, 3, "bilateral", "sigma_space");
            cv::Mat out;
            cv::bilateralFilter(*m, out, d, sigma_color, sigma_space);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_sobel(fwrap& _fw) {
        guard("sobel", [&] {
            cv::Mat* m = image(_fw, 0, "sobel", "img");
            int dx = static_cast<int>(integer(_fw, 1, "sobel", "dx"));
            int dy = static_cast<int>(integer(_fw, 2, "sobel", "dy"));
            int k = 3;
            if (_fw.size() > 3) {
                if (_fw[3].is<std::string>()) {
                    const std::string& ks = _fw[3].to<std::string>();
                    if (ks == "scharr") k = cv::FILTER_SCHARR;
                    else fail("sobel", "ksize string must be 'scharr'", error_type::ArgError);
                } else {
                    std::int64_t kv = integer(_fw, 3, "sobel", "ksize");
                    if (kv != -1 && kv != 1 && kv != 3 && kv != 5 && kv != 7)
                        fail("sobel", "ksize must be -1 ('scharr'), 1, 3, 5 or 7", error_type::ArgError);
                    k = static_cast<int>(kv);
                }
            }
            if (dx < 0 || dy < 0 || dx + dy == 0)
                fail("sobel", "dx and dy must be non-negative and not both zero", error_type::ArgError);
            if (k == cv::FILTER_SCHARR && dx + dy != 1)
                fail("sobel", "scharr requires dx + dy == 1", error_type::ArgError);
            cv::Mat out;
            cv::Sobel(*m, out, CV_16S, dx, dy, k);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_laplacian(fwrap& _fw) {
        guard("laplacian", [&] {
            cv::Mat* m = image(_fw, 0, "laplacian", "img");
            std::int64_t k = integer_or(_fw, 1, "laplacian", "ksize", 1);
            if (k != 1 && k != 3 && k != 5 && k != 7)
                fail("laplacian", "ksize must be 1, 3, 5 or 7", error_type::ArgError);
            cv::Mat out;
            cv::Laplacian(*m, out, CV_16S, static_cast<int>(k));
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_canny(fwrap& _fw) {
        guard("canny", [&] {
            cv::Mat* m = image(_fw, 0, "canny", "img");
            double low = number(_fw, 1, "canny", "low");
            double high = number(_fw, 2, "canny", "high");
            int aperture = static_cast<int>(integer_or(_fw, 3, "canny", "aperture", 3));
            bool l2_gradient = boolean_or(_fw, 4, "canny", "l2_gradient", false);
            cv::Mat out;
            cv::Canny(*m, out, low, high, aperture, l2_gradient);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_filter2d(fwrap& _fw) {
        guard("filter2d", [&] {
            cv::Mat* m = image(_fw, 0, "filter2d", "img");
            const alx::variant& kv = req(_fw, 1, "filter2d", "kernel");
            cv::Mat kernel;
            if (kv.is<alx::anyptr>()) {
                cv::Mat* km = image(_fw, 1, "filter2d", "kernel");
                if (km->channels() != 1) fail("filter2d", "'kernel' must be single-channel", error_type::ArgError);
                kernel = *km;
            } else if (kv.is<alx::varvec>()) {
                const alx::varvec& rows = kv.to<alx::varvec>();
                if (rows.empty() || !rows[0].is<alx::varvec>())
                    fail("filter2d", "'kernel' expected 2D numeric vec", error_type::ArgError);
                size_t ncols = rows[0].to<alx::varvec>().size();
                if (ncols == 0) fail("filter2d", "'kernel' rows must not be empty", error_type::ArgError);
                kernel.create(static_cast<int>(rows.size()), static_cast<int>(ncols), CV_32FC1);
                for (size_t r = 0; r < rows.size(); r++) {
                    if (!rows[r].is<alx::varvec>())
                        fail("filter2d", "'kernel' expected 2D numeric vec", error_type::TypeError);
                    const alx::varvec& row = rows[r].to<alx::varvec>();
                    if (row.size() != ncols)
                        fail("filter2d", "'kernel' rows must have equal length", error_type::ArgError);
                    float* p = kernel.ptr<float>(static_cast<int>(r));
                    for (size_t c = 0; c < ncols; c++) p[c] = static_cast<float>(num_val(row[c], "filter2d", "kernel"));
                }
            } else {
                fail("filter2d", "'kernel' expected image handle or 2D vec", error_type::TypeError);
            }
            int ddepth = optional_depth(_fw, 2, "filter2d", "ddepth", -1);
            double delta = number_or(_fw, 3, "filter2d", "delta", 0.0);
            if (!std::isfinite(delta)) fail("filter2d", "'delta' must be finite", error_type::ArgError);
            int border = border_mode_of(text_or(_fw, 4, "filter2d", "border", "reflect101"), "filter2d");
            cv::Mat out;
            cv::filter2D(*m, out, ddepth, kernel, cv::Point(-1, -1), delta, border);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_gabor_kernel(fwrap& _fw) {
        guard("gabor_kernel", [&] {
            cv::Size sz = ksize_of(_fw, 0, "gabor_kernel", false, false);
            double sigma = number(_fw, 1, "gabor_kernel", "sigma");
            double theta = number(_fw, 2, "gabor_kernel", "theta");
            double lambd = number(_fw, 3, "gabor_kernel", "lambd");
            double gamma = number_or(_fw, 4, "gabor_kernel", "gamma", 0.5);
            double psi = number_or(_fw, 5, "gabor_kernel", "psi", CV_PI * 0.5);
            if (!std::isfinite(sigma) || sigma <= 0.0)
                fail("gabor_kernel", "'sigma' must be > 0", error_type::ArgError);
            if (!std::isfinite(theta) || !std::isfinite(psi))
                fail("gabor_kernel", "'theta'/'psi' must be finite", error_type::ArgError);
            if (!std::isfinite(lambd) || lambd <= 0.0)
                fail("gabor_kernel", "'lambd' must be > 0", error_type::ArgError);
            if (!std::isfinite(gamma) || gamma <= 0.0)
                fail("gabor_kernel", "'gamma' must be > 0", error_type::ArgError);
            cv::Mat out = cv::getGaborKernel(sz, sigma, theta, lambd, gamma, psi, CV_32F);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_pyr_down(fwrap& _fw) {
        guard("pyr_down", [&] {
            cv::Mat* m = image(_fw, 0, "pyr_down", "img");
            std::int64_t w = integer_or(_fw, 1, "pyr_down", "width", 0);
            std::int64_t h = integer_or(_fw, 2, "pyr_down", "height", 0);
            if (w < 0 || h < 0 || w > INT_MAX || h > INT_MAX || ((w == 0) != (h == 0)))
                fail("pyr_down", "invalid output size", error_type::ArgError);
            int border = border_mode_of(text_or(_fw, 3, "pyr_down", "border", "reflect101"), "pyr_down");
            if (border == cv::BORDER_CONSTANT || border == cv::BORDER_WRAP)
                fail("pyr_down", "border mode not supported by pyr_down", error_type::ArgError);
            cv::Mat out;
            cv::pyrDown(*m, out, cv::Size(static_cast<int>(w), static_cast<int>(h)), border);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_pyr_up(fwrap& _fw) {
        guard("pyr_up", [&] {
            cv::Mat* m = image(_fw, 0, "pyr_up", "img");
            std::int64_t w = integer_or(_fw, 1, "pyr_up", "width", 0);
            std::int64_t h = integer_or(_fw, 2, "pyr_up", "height", 0);
            if (w < 0 || h < 0 || w > INT_MAX || h > INT_MAX || ((w == 0) != (h == 0)))
                fail("pyr_up", "invalid output size", error_type::ArgError);
            int border = border_mode_of(text_or(_fw, 3, "pyr_up", "border", "reflect101"), "pyr_up");
            if (border == cv::BORDER_CONSTANT || border == cv::BORDER_WRAP)
                fail("pyr_up", "border mode not supported by pyr_up", error_type::ArgError);
            cv::Mat out;
            cv::pyrUp(*m, out, cv::Size(static_cast<int>(w), static_cast<int>(h)), border);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_dft(fwrap& _fw) {
        guard("dft", [&] {
            cv::Mat* m = image(_fw, 0, "dft", "img");
            if (m->channels() != 1 && m->channels() != 2)
                fail("dft", "'img' must have 1 or 2 channels", error_type::ArgError);
            bool pad = boolean_or(_fw, 1, "dft", "pad", false);
            cv::Mat src;
            if (m->depth() == CV_32F || m->depth() == CV_64F)
                src = *m;
            else
                m->convertTo(src, CV_32F);
            if (pad) {
                int opt_h = cv::getOptimalDFTSize(src.rows);
                int opt_w = cv::getOptimalDFTSize(src.cols);
                if (opt_h != src.rows || opt_w != src.cols) {
                    cv::Mat padded;
                    cv::copyMakeBorder(src, padded, 0, opt_h - src.rows, 0, opt_w - src.cols, cv::BORDER_CONSTANT,
                                       cv::Scalar::all(0));
                    src = std::move(padded);
                }
            }
            cv::Mat out;
            cv::dft(src, out, cv::DFT_COMPLEX_OUTPUT);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_idft(fwrap& _fw) {
        guard("idft", [&] {
            cv::Mat* m = image(_fw, 0, "idft", "spec");
            if ((m->depth() != CV_32F && m->depth() != CV_64F) || (m->channels() != 1 && m->channels() != 2))
                fail("idft", "'spec' must be 32f or 64f with 1 or 2 channels", error_type::ArgError);
            bool real_only = boolean_or(_fw, 1, "idft", "real_only", true);
            bool scale = boolean_or(_fw, 2, "idft", "scale", true);
            int flags = (real_only ? cv::DFT_REAL_OUTPUT : 0) | (scale ? cv::DFT_SCALE : 0);
            cv::Mat out;
            cv::idft(*m, out, flags);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_inpaint(fwrap& _fw) {
        guard("inpaint", [&] {
            cv::Mat* m = image(_fw, 0, "inpaint", "img");
            if (m->depth() != CV_8U || (m->channels() != 1 && m->channels() != 3))
                fail("inpaint", "'img' must be 8u 1- or 3-channel", error_type::ArgError);
            cv::Mat* mask = image(_fw, 1, "inpaint", "mask");
            require_8uc1(*mask, "inpaint", "mask");
            if (mask->size() != m->size()) fail("inpaint", "'mask' size must match input image", error_type::ArgError);
            double radius = number_or(_fw, 2, "inpaint", "radius", 3.0);
            if (!std::isfinite(radius) || radius <= 0.0)
                fail("inpaint", "'radius' must be > 0", error_type::ArgError);
            const char* ms = text_or(_fw, 3, "inpaint", "method", "telea");
            int flags = cv::INPAINT_TELEA;
            if (std::strcmp(ms, "telea") == 0)
                flags = cv::INPAINT_TELEA;
            else if (std::strcmp(ms, "ns") == 0)
                flags = cv::INPAINT_NS;
            else
                fail("inpaint", std::string("unknown method '") + ms + "'", error_type::ArgError);
            cv::Mat out;
            cv::inpaint(*m, *mask, out, radius, flags);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_denoise_nlm(fwrap& _fw) {
        guard("denoise_nlm", [&] {
            cv::Mat* m = image(_fw, 0, "denoise_nlm", "img");
            if (m->depth() != CV_8U || (m->channels() != 1 && m->channels() != 3))
                fail("denoise_nlm", "'img' must be 8u 1- or 3-channel", error_type::ArgError);
            double h = number_or(_fw, 1, "denoise_nlm", "h", 3.0);
            double h_color = number_or(_fw, 2, "denoise_nlm", "h_color", h);
            int tmpl = positive_int_or(_fw, 3, "denoise_nlm", "template_win", 7);
            int srch = positive_int_or(_fw, 4, "denoise_nlm", "search_win", 21);
            if (!std::isfinite(h) || h < 0.0 || !std::isfinite(h_color) || h_color < 0.0)
                fail("denoise_nlm", "'h'/'h_color' must be >= 0", error_type::ArgError);
            if (tmpl % 2 == 0 || srch % 2 == 0)
                fail("denoise_nlm", "window sizes must be odd", error_type::ArgError);
            cv::Mat out;
            if (m->channels() == 1)
                cv::fastNlMeansDenoising(*m, out, static_cast<float>(h), tmpl, srch);
            else
                cv::fastNlMeansDenoisingColored(*m, out, static_cast<float>(h), static_cast<float>(h_color), tmpl,
                                                srch);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_dft_shift(fwrap& _fw) {
        guard("dft_shift", [&] {
            cv::Mat* m = image(_fw, 0, "dft_shift", "img");
            int rows = m->rows;
            int cols = m->cols;
            int cy = rows / 2;
            int cx = cols / 2;
            int ry = rows - cy;
            int rx = cols - cx;
            cv::Mat out(rows, cols, m->type());
            (*m)(cv::Rect(0, 0, cx, cy)).copyTo(out(cv::Rect(rx, ry, cx, cy)));
            (*m)(cv::Rect(cx, 0, rx, cy)).copyTo(out(cv::Rect(0, ry, rx, cy)));
            (*m)(cv::Rect(0, cy, cx, ry)).copyTo(out(cv::Rect(rx, 0, cx, ry)));
            (*m)(cv::Rect(cx, cy, rx, ry)).copyTo(out(cv::Rect(0, 0, rx, ry)));
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_edge_preserving(fwrap& _fw) {
        guard("edge_preserving", [&] {
            cv::Mat* m = image(_fw, 0, "edge_preserving", "img");
            if (m->type() != CV_8UC3) fail("edge_preserving", "'img' must be 8uc3", error_type::ArgError);
            const char* f_str = text_or(_fw, 1, "edge_preserving", "flags", "recursive");
            int flags = cv::RECURS_FILTER;
            if (std::strcmp(f_str, "recursive") == 0) flags = cv::RECURS_FILTER;
            else if (std::strcmp(f_str, "normconv") == 0) flags = cv::NORMCONV_FILTER;
            else fail("edge_preserving", std::string("unknown flags '") + f_str + "'", error_type::ArgError);
            double sigma_s = number_or(_fw, 2, "edge_preserving", "sigma_s", 60.0);
            double sigma_r = number_or(_fw, 3, "edge_preserving", "sigma_r", 0.4);
            if (!std::isfinite(sigma_s) || sigma_s < 0.0 || sigma_s > 200.0 || !std::isfinite(sigma_r) ||
                sigma_r < 0.0 || sigma_r > 1.0)
                fail("edge_preserving", "sigma_s must be in [0,200], sigma_r in [0,1]", error_type::ArgError);
            cv::Mat out;
            cv::edgePreservingFilter(*m, out, flags, static_cast<float>(sigma_s), static_cast<float>(sigma_r));
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_detail_enhance(fwrap& _fw) {
        guard("detail_enhance", [&] {
            cv::Mat* m = image(_fw, 0, "detail_enhance", "img");
            if (m->type() != CV_8UC3) fail("detail_enhance", "'img' must be 8uc3", error_type::ArgError);
            double sigma_s = number_or(_fw, 1, "detail_enhance", "sigma_s", 10.0);
            double sigma_r = number_or(_fw, 2, "detail_enhance", "sigma_r", 0.15);
            if (!std::isfinite(sigma_s) || sigma_s < 0.0 || sigma_s > 200.0 || !std::isfinite(sigma_r) ||
                sigma_r < 0.0 || sigma_r > 1.0)
                fail("detail_enhance", "sigma_s must be in [0,200], sigma_r in [0,1]", error_type::ArgError);
            cv::Mat out;
            cv::detailEnhance(*m, out, static_cast<float>(sigma_s), static_cast<float>(sigma_r));
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_seamless_clone(fwrap& _fw) {
        guard("seamless_clone", [&] {
            cv::Mat* src = image(_fw, 0, "seamless_clone", "src");
            cv::Mat* dst = image(_fw, 1, "seamless_clone", "dst");
            cv::Mat* mask = image(_fw, 2, "seamless_clone", "mask");
            if (src->type() != CV_8UC3 || dst->type() != CV_8UC3)
                fail("seamless_clone", "'src' and 'dst' must be 8uc3", error_type::ArgError);
            require_8uc1(*mask, "seamless_clone", "mask");
            if (mask->size() != src->size())
                fail("seamless_clone", "'mask' size must match 'src'", error_type::ArgError);
            int cx = static_cast<int>(integer(_fw, 3, "seamless_clone", "cx"));
            int cy = static_cast<int>(integer(_fw, 4, "seamless_clone", "cy"));
            const char* mode_str = text_or(_fw, 5, "seamless_clone", "mode", "normal");
            int mode = cv::NORMAL_CLONE;
            if (std::strcmp(mode_str, "normal") == 0) mode = cv::NORMAL_CLONE;
            else if (std::strcmp(mode_str, "mixed") == 0) mode = cv::MIXED_CLONE;
            else if (std::strcmp(mode_str, "monochrome") == 0) mode = cv::MONOCHROME_TRANSFER;
            else fail("seamless_clone", std::string("unknown mode '") + mode_str + "'", error_type::ArgError);
            cv::Mat out;
            cv::seamlessClone(*src, *dst, *mask, cv::Point(cx, cy), out, mode);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    // --- morphology ---
    void fn_erode(fwrap& _fw) {
        guard("erode", [&] {
            cv::Mat* m = image(_fw, 0, "erode", "img");
            cv::Mat kernel = kernel_of(_fw, 1, 3, "erode");
            int iterations = positive_int_or(_fw, 2, "erode", "iterations", 1);
            cv::Mat out;
            cv::erode(*m, out, kernel, cv::Point(-1, -1), iterations);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_dilate(fwrap& _fw) {
        guard("dilate", [&] {
            cv::Mat* m = image(_fw, 0, "dilate", "img");
            cv::Mat kernel = kernel_of(_fw, 1, 3, "dilate");
            int iterations = positive_int_or(_fw, 2, "dilate", "iterations", 1);
            cv::Mat out;
            cv::dilate(*m, out, kernel, cv::Point(-1, -1), iterations);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_morphology(fwrap& _fw) {
        guard("morphology", [&] {
            cv::Mat* m = image(_fw, 0, "morphology", "img");
            int op = morph_of(text(_fw, 1, "morphology", "op"), "morphology");
            if (op == cv::MORPH_HITMISS) require_8uc1(*m, "morphology", "img");
            cv::Mat kernel = kernel_of(_fw, 2, 4, "morphology");
            int iterations = positive_int_or(_fw, 3, "morphology", "iterations", 1);
            int border = border_mode_of(text_or(_fw, 5, "morphology", "border", "constant"), "morphology");
            cv::Mat out;
            cv::morphologyEx(*m, out, op, kernel, cv::Point(-1, -1), iterations, border);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    cv::Scalar parse_scalar_arg(fwrap& _fw, size_t _i, const char* _fn, const char* _name, int _channels,
                                const cv::Scalar& _def) {
        if (_i >= _fw.size() || _fw[_i].null()) return _def;
        const alx::variant& v = _fw[_i];
        if (v.is<alx::int_64>() || v.is<double>()) return cv::Scalar::all(num_val(v, _fn, _name));
        if (v.is<alx::varvec>()) {
            const alx::varvec& arr = v.to<alx::varvec>();
            if (static_cast<int>(arr.size()) != _channels)
                fail(_fn, std::string("'") + _name + "' vec length must match image channels", error_type::ArgError);
            cv::Scalar s = cv::Scalar::all(0);
            for (int c = 0; c < _channels; c++) s[c] = num_val(arr[static_cast<size_t>(c)], _fn, _name);
            return s;
        }
        fail(_fn, std::string("'") + _name + "' expected number or vec", error_type::TypeError);
    }

    void fn_distance_transform(fwrap& _fw) {
        guard("distance_transform", [&] {
            cv::Mat* m = image(_fw, 0, "distance_transform", "img");
            require_8uc1(*m, "distance_transform", "img");
            const char* d_str = text_or(_fw, 1, "distance_transform", "dist", "l2");
            int dist_type = cv::DIST_L2;
            if (std::strcmp(d_str, "l2") == 0)
                dist_type = cv::DIST_L2;
            else if (std::strcmp(d_str, "l1") == 0)
                dist_type = cv::DIST_L1;
            else if (std::strcmp(d_str, "c") == 0)
                dist_type = cv::DIST_C;
            else
                fail("distance_transform", std::string("unknown dist '") + d_str + "'", error_type::ArgError);
            std::int64_t mask_sz = integer_or(_fw, 2, "distance_transform", "mask_size", 5);
            if (mask_sz != 0 && mask_sz != 3 && mask_sz != 5)
                fail("distance_transform", "'mask_size' must be 0, 3, or 5", error_type::ArgError);
            cv::Mat out;
            cv::distanceTransform(*m, out, dist_type, static_cast<int>(mask_sz), CV_32F);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_watershed(fwrap& _fw) {
        guard("watershed", [&] {
            cv::Mat* m = image(_fw, 0, "watershed", "img");
            cv::Mat* mk = image(_fw, 1, "watershed", "markers");
            if (m->type() != CV_8UC3) fail("watershed", "'img' must be 8u 3-channel", error_type::ArgError);
            if (mk->type() != CV_32SC1) fail("watershed", "'markers' must be 32s single-channel", error_type::ArgError);
            if (m->size() != mk->size())
                fail("watershed", "'markers' size must match input image", error_type::ArgError);
            cv::Mat out = mk->clone();
            cv::watershed(*m, out);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_flood_fill(fwrap& _fw) {
        guard("flood_fill", [&] {
            cv::Mat* m = image(_fw, 0, "flood_fill", "img");
            if ((m->depth() != CV_8U && m->depth() != CV_32F) || (m->channels() != 1 && m->channels() != 3))
                fail("flood_fill", "'img' must be 8u or 32f with 1 or 3 channels", error_type::ArgError);
            std::int64_t x = integer(_fw, 1, "flood_fill", "x");
            std::int64_t y = integer(_fw, 2, "flood_fill", "y");
            if (x < 0 || y < 0 || x >= m->cols || y >= m->rows)
                fail("flood_fill", "seed point outside image", error_type::ArgError);
            req(_fw, 3, "flood_fill", "new_val");
            if (_fw[3].null()) fail("flood_fill", "'new_val' expected number or vec", error_type::TypeError);
            cv::Scalar new_val = parse_scalar_arg(_fw, 3, "flood_fill", "new_val", m->channels(), cv::Scalar::all(0));
            cv::Scalar lo = parse_scalar_arg(_fw, 4, "flood_fill", "lo_diff", m->channels(), cv::Scalar::all(0));
            cv::Scalar up = parse_scalar_arg(_fw, 5, "flood_fill", "up_diff", m->channels(), cv::Scalar::all(0));
            std::int64_t conn = integer_or(_fw, 6, "flood_fill", "conn", 4);
            if (conn != 4 && conn != 8) fail("flood_fill", "'conn' must be 4 or 8", error_type::ArgError);

            cv::Mat out = m->clone();
            cv::Rect rect;
            int area = 0;
            if (_fw.size() > 7 && !_fw[7].null()) {
                cv::Mat* mask_in = image(_fw, 7, "flood_fill", "mask");
                require_8uc1(*mask_in, "flood_fill", "mask");
                cv::Mat mask;
                if (mask_in->cols == m->cols + 2 && mask_in->rows == m->rows + 2) {
                    mask = mask_in->clone();
                } else if (mask_in->size() == m->size()) {
                    cv::copyMakeBorder(*mask_in, mask, 1, 1, 1, 1, cv::BORDER_CONSTANT, cv::Scalar(0));
                } else {
                    fail("flood_fill", "'mask' size must be (w, h) or (w+2, h+2)", error_type::ArgError);
                }
                area = cv::floodFill(out, mask, cv::Point(static_cast<int>(x), static_cast<int>(y)), new_val, &rect, lo,
                                     up, static_cast<int>(conn));
            } else {
                area = cv::floodFill(out, cv::Point(static_cast<int>(x), static_cast<int>(y)), new_val, &rect, lo, up,
                                     static_cast<int>(conn));
            }
            alx::varmap rmap;
            rmap["x"] = alx::variant(static_cast<alx::int_64>(rect.x));
            rmap["y"] = alx::variant(static_cast<alx::int_64>(rect.y));
            rmap["w"] = alx::variant(static_cast<alx::int_64>(rect.width));
            rmap["h"] = alx::variant(static_cast<alx::int_64>(rect.height));
            alx::varmap res;
            res["img"] = wrap(std::move(out));
            res["area"] = alx::variant(static_cast<alx::int_64>(area));
            res["rect"] = alx::variant(std::move(rmap));
            _fw.freturn(alx::variant(std::move(res)));
        });
    }

    void fn_grabcut(fwrap& _fw) {
        guard("grabcut", [&] {
            cv::Mat* m = image(_fw, 0, "grabcut", "img");
            if (m->type() != CV_8UC3) fail("grabcut", "'img' must be 8uc3", error_type::ArgError);
            const alx::variant& rv = req(_fw, 1, "grabcut", "rect");
            cv::Rect rect;
            if (rv.is<alx::varvec>()) {
                const alx::varvec& arr = rv.to<alx::varvec>();
                if (arr.size() != 4) fail("grabcut", "'rect' vec must have 4 elements [x,y,w,h]", error_type::ArgError);
                rect = cv::Rect(static_cast<int>(num_val(arr[0], "grabcut", "rect")),
                                static_cast<int>(num_val(arr[1], "grabcut", "rect")),
                                static_cast<int>(num_val(arr[2], "grabcut", "rect")),
                                static_cast<int>(num_val(arr[3], "grabcut", "rect")));
            } else if (rv.is<alx::varmap>()) {
                const alx::varmap& mp = rv.to<alx::varmap>();
                auto get_k = [&](const char* k1, const char* k2) {
                    auto it = mp.find(k1);
                    if (it == mp.end() && k2) it = mp.find(k2);
                    if (it == mp.end()) fail("grabcut", std::string("'rect' missing '") + k1 + "'", error_type::ArgError);
                    return static_cast<int>(num_val(*it->second, "grabcut", "rect"));
                };
                rect = cv::Rect(get_k("x", nullptr), get_k("y", nullptr), get_k("width", "w"), get_k("height", "h"));
            } else {
                fail("grabcut", "'rect' expected [x,y,w,h] or {x,y,width,height}", error_type::TypeError);
            }
            if (rect.width <= 0 || rect.height <= 0 || rect.x < 0 || rect.y < 0 ||
                rect.x + rect.width > m->cols || rect.y + rect.height > m->rows)
                fail("grabcut", "'rect' out of image bounds", error_type::ArgError);
            int iter = positive_int_or(_fw, 2, "grabcut", "iterations", 5);
            cv::Mat mask(m->size(), CV_8UC1, cv::Scalar(cv::GC_BGD));
            cv::Mat bgd, fgd;
            cv::grabCut(*m, mask, rect, bgd, fgd, iter, cv::GC_INIT_WITH_RECT);
            cv::Mat out(m->size(), CV_8UC1);
            for (int r = 0; r < mask.rows; r++) {
                const uchar* sp = mask.ptr<uchar>(r);
                uchar* dp = out.ptr<uchar>(r);
                for (int c = 0; c < mask.cols; c++)
                    dp[c] = (sp[c] == cv::GC_FGD || sp[c] == cv::GC_PR_FGD) ? 255 : 0;
            }
            _fw.freturn(wrap(std::move(out)));
        });
    }

    // --- drawing: all mutate the handle in place and return it ---
    void fn_line(fwrap& _fw) {
        guard("line", [&] {
            cv::Mat* m = image(_fw, 0, "line", "img");
            int x1 = static_cast<int>(integer(_fw, 1, "line", "x1"));
            int y1 = static_cast<int>(integer(_fw, 2, "line", "y1"));
            int x2 = static_cast<int>(integer(_fw, 3, "line", "x2"));
            int y2 = static_cast<int>(integer(_fw, 4, "line", "y2"));
            cv::Scalar c = color_of(integer(_fw, 5, "line", "color"), m->channels(), "line", "color");
            int thickness = static_cast<int>(integer_or(_fw, 6, "line", "thickness", 1));
            int line_type = static_cast<int>(integer_or(_fw, 7, "line", "line_type", 8));
            cv::line(*m, cv::Point(x1, y1), cv::Point(x2, y2), c, thickness, line_type);
            _fw.freturn(_fw[0]);
        });
    }

    void fn_rect(fwrap& _fw) {
        guard("rect", [&] {
            cv::Mat* m = image(_fw, 0, "rect", "img");
            int x = static_cast<int>(integer(_fw, 1, "rect", "x"));
            int y = static_cast<int>(integer(_fw, 2, "rect", "y"));
            int w = static_cast<int>(integer(_fw, 3, "rect", "width"));
            int h = static_cast<int>(integer(_fw, 4, "rect", "height"));
            cv::Scalar c = color_of(integer(_fw, 5, "rect", "color"), m->channels(), "rect", "color");
            int thickness = static_cast<int>(integer_or(_fw, 6, "rect", "thickness", 1));
            int line_type = static_cast<int>(integer_or(_fw, 7, "rect", "line_type", 8));
            cv::rectangle(*m, cv::Rect(x, y, w, h), c, thickness, line_type);
            _fw.freturn(_fw[0]);
        });
    }

    void fn_circle(fwrap& _fw) {
        guard("circle", [&] {
            cv::Mat* m = image(_fw, 0, "circle", "img");
            int cx = static_cast<int>(integer(_fw, 1, "circle", "cx"));
            int cy = static_cast<int>(integer(_fw, 2, "circle", "cy"));
            int r = static_cast<int>(integer(_fw, 3, "circle", "radius"));
            cv::Scalar c = color_of(integer(_fw, 4, "circle", "color"), m->channels(), "circle", "color");
            int thickness = static_cast<int>(integer_or(_fw, 5, "circle", "thickness", 1));
            int line_type = static_cast<int>(integer_or(_fw, 6, "circle", "line_type", 8));
            cv::circle(*m, cv::Point(cx, cy), r, c, thickness, line_type);
            _fw.freturn(_fw[0]);
        });
    }

    void fn_ellipse(fwrap& _fw) {
        guard("ellipse", [&] {
            cv::Mat* m = image(_fw, 0, "ellipse", "img");
            int cx = static_cast<int>(integer(_fw, 1, "ellipse", "cx"));
            int cy = static_cast<int>(integer(_fw, 2, "ellipse", "cy"));
            int ax = static_cast<int>(integer(_fw, 3, "ellipse", "ax"));
            int ay = static_cast<int>(integer(_fw, 4, "ellipse", "ay"));
            double angle = number(_fw, 5, "ellipse", "angle");
            double start = number(_fw, 6, "ellipse", "start");
            double end = number(_fw, 7, "ellipse", "end");
            cv::Scalar c = color_of(integer(_fw, 8, "ellipse", "color"), m->channels(), "ellipse", "color");
            int thickness = static_cast<int>(integer_or(_fw, 9, "ellipse", "thickness", 1));
            int line_type = static_cast<int>(integer_or(_fw, 10, "ellipse", "line_type", 8));
            cv::ellipse(*m, cv::Point(cx, cy), cv::Size(ax, ay), angle, start, end, c, thickness, line_type);
            _fw.freturn(_fw[0]);
        });
    }

    void fn_text(fwrap& _fw) {
        guard("text", [&] {
            cv::Mat* m = image(_fw, 0, "text", "img");
            const std::string& s = text(_fw, 1, "text", "text");
            int x = static_cast<int>(integer(_fw, 2, "text", "x"));
            int y = static_cast<int>(integer(_fw, 3, "text", "y"));
            double scale = number(_fw, 4, "text", "scale");
            cv::Scalar c = color_of(integer(_fw, 5, "text", "color"), m->channels(), "text", "color");
            int thickness = static_cast<int>(integer_or(_fw, 6, "text", "thickness", 1));
            int font = font_of(text_or(_fw, 7, "text", "font", "simplex"), "text");
            int line_type = static_cast<int>(integer_or(_fw, 8, "text", "line_type", 8));
            cv::putText(*m, s, cv::Point(x, y), font, scale, c, thickness, line_type);
            _fw.freturn(_fw[0]);
        });
    }

    void fn_polylines(fwrap& _fw) {
        guard("polylines", [&] {
            cv::Mat* m = image(_fw, 0, "polylines", "img");
            auto polys = parse_poly_list_2i(_fw, 1, "polylines", "points", 2);
            bool closed = boolean(_fw, 2, "polylines", "closed");
            cv::Scalar c = color_of(integer(_fw, 3, "polylines", "color"), m->channels(), "polylines", "color");
            int thickness = positive_int_or(_fw, 4, "polylines", "thickness", 1);
            int line_type = static_cast<int>(integer_or(_fw, 5, "polylines", "line_type", 8));
            cv::polylines(*m, polys, closed, c, thickness, line_type);
            _fw.freturn(_fw[0]);
        });
    }

    void fn_fill_poly(fwrap& _fw) {
        guard("fill_poly", [&] {
            cv::Mat* m = image(_fw, 0, "fill_poly", "img");
            auto polys = parse_poly_list_2i(_fw, 1, "fill_poly", "points", 3);
            cv::Scalar c = color_of(integer(_fw, 2, "fill_poly", "color"), m->channels(), "fill_poly", "color");
            int line_type = static_cast<int>(integer_or(_fw, 3, "fill_poly", "line_type", 8));
            cv::fillPoly(*m, polys, c, line_type);
            _fw.freturn(_fw[0]);
        });
    }

    void fn_draw_contours(fwrap& _fw) {
        guard("contours", [&] {
            cv::Mat* m = image(_fw, 0, "contours", "img");
            const alx::variant& cv_arg = req(_fw, 1, "contours", "contours");
            if (!cv_arg.is<alx::varvec>())
                fail("contours", "'contours' expected vec of polygons", error_type::TypeError);
            const alx::varvec& list = cv_arg.to<alx::varvec>();
            std::int64_t index = integer(_fw, 2, "contours", "index");
            cv::Scalar c = color_of(integer(_fw, 3, "contours", "color"), m->channels(), "contours", "color");
            int thickness = static_cast<int>(integer_or(_fw, 4, "contours", "thickness", 1));
            int line_type = static_cast<int>(integer_or(_fw, 5, "contours", "line_type", 8));

            if (list.empty()) {
                if (index >= 0) fail("contours", "'index' out of range", error_type::ArgError);
                _fw.freturn(_fw[0]);
                return;
            }
            if (index >= static_cast<std::int64_t>(list.size()))
                fail("contours", "'index' out of range", error_type::ArgError);

            std::vector<std::vector<cv::Point>> polys;
            polys.reserve(list.size());
            for (const alx::variant& poly : list) polys.push_back(parse_points_2i(poly, "contours", "contours", 1));
            cv::drawContours(*m, polys, static_cast<int>(index), c, thickness, line_type);
            _fw.freturn(_fw[0]);
        });
    }

    int marker_type_of(const char* _s, const char* _fn) {
        if (std::strcmp(_s, "cross") == 0) return cv::MARKER_CROSS;
        if (std::strcmp(_s, "tilted_cross") == 0) return cv::MARKER_TILTED_CROSS;
        if (std::strcmp(_s, "star") == 0) return cv::MARKER_STAR;
        if (std::strcmp(_s, "diamond") == 0) return cv::MARKER_DIAMOND;
        if (std::strcmp(_s, "square") == 0) return cv::MARKER_SQUARE;
        if (std::strcmp(_s, "triangle_up") == 0) return cv::MARKER_TRIANGLE_UP;
        if (std::strcmp(_s, "triangle_down") == 0) return cv::MARKER_TRIANGLE_DOWN;
        fail(_fn, std::string("unknown marker type '") + _s + "'", error_type::ArgError);
    }

    void fn_marker(fwrap& _fw) {
        guard("marker", [&] {
            cv::Mat* m = image(_fw, 0, "marker", "img");
            int x = static_cast<int>(integer(_fw, 1, "marker", "x"));
            int y = static_cast<int>(integer(_fw, 2, "marker", "y"));
            cv::Scalar c = color_of(integer(_fw, 3, "marker", "color"), m->channels(), "marker", "color");
            int mtype = marker_type_of(text_or(_fw, 4, "marker", "type", "cross"), "marker");
            int size = positive_int_or(_fw, 5, "marker", "size", 20);
            int thickness = positive_int_or(_fw, 6, "marker", "thickness", 1);
            int line_type = static_cast<int>(integer_or(_fw, 7, "marker", "line_type", 8));
            cv::drawMarker(*m, cv::Point(x, y), c, mtype, size, thickness, line_type);
            _fw.freturn(_fw[0]);
        });
    }

    void fn_arrowed_line(fwrap& _fw) {
        guard("arrowed_line", [&] {
            cv::Mat* m = image(_fw, 0, "arrowed_line", "img");
            int x1 = static_cast<int>(integer(_fw, 1, "arrowed_line", "x1"));
            int y1 = static_cast<int>(integer(_fw, 2, "arrowed_line", "y1"));
            int x2 = static_cast<int>(integer(_fw, 3, "arrowed_line", "x2"));
            int y2 = static_cast<int>(integer(_fw, 4, "arrowed_line", "y2"));
            cv::Scalar c = color_of(integer(_fw, 5, "arrowed_line", "color"), m->channels(), "arrowed_line", "color");
            int thickness = positive_int_or(_fw, 6, "arrowed_line", "thickness", 1);
            double tip = number_or(_fw, 7, "arrowed_line", "tip_length", 0.1);
            if (!std::isfinite(tip) || tip <= 0.0)
                fail("arrowed_line", "'tip_length' must be positive", error_type::ArgError);
            int line_type = static_cast<int>(integer_or(_fw, 8, "arrowed_line", "line_type", 8));
            cv::arrowedLine(*m, cv::Point(x1, y1), cv::Point(x2, y2), c, thickness, line_type, 0, tip);
            _fw.freturn(_fw[0]);
        });
    }

    void fn_text_size(fwrap& _fw) {
        guard("text_size", [&] {
            const std::string& s = text(_fw, 0, "text_size", "text");
            double scale = number(_fw, 1, "text_size", "scale");
            if (!std::isfinite(scale) || scale <= 0.0)
                fail("text_size", "'scale' must be positive", error_type::ArgError);
            int thickness = positive_int_or(_fw, 2, "text_size", "thickness", 1);
            int font = font_of(text_or(_fw, 3, "text_size", "font", "simplex"), "text_size");
            int baseline = 0;
            cv::Size sz = cv::getTextSize(s, font, scale, thickness, &baseline);
            alx::varmap out;
            out["width"] = alx::variant(static_cast<alx::int_64>(sz.width));
            out["height"] = alx::variant(static_cast<alx::int_64>(sz.height));
            out["baseline"] = alx::variant(static_cast<alx::int_64>(baseline));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    // --- arithmetic ---
    void fn_add(fwrap& _fw) {
        guard("add", [&] {
            cv::Mat* a = image(_fw, 0, "add", "a");
            ScalarOrMat b = parse_scalar_or_mat(_fw, 1, "add", "b", a->channels());
            cv::Mat mask = optional_mask(_fw, 2, "add", a->size());
            cv::Mat out;
            if (b.mat) cv::add(*a, *b.mat, out, mask);
            else cv::add(*a, b.scalar, out, mask);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_subtract(fwrap& _fw) {
        guard("subtract", [&] {
            cv::Mat* a = image(_fw, 0, "subtract", "a");
            ScalarOrMat b = parse_scalar_or_mat(_fw, 1, "subtract", "b", a->channels());
            cv::Mat mask = optional_mask(_fw, 2, "subtract", a->size());
            cv::Mat out;
            if (b.mat) cv::subtract(*a, *b.mat, out, mask);
            else cv::subtract(*a, b.scalar, out, mask);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_absdiff(fwrap& _fw) {
        guard("absdiff", [&] {
            cv::Mat* a = image(_fw, 0, "absdiff", "a");
            ScalarOrMat b = parse_scalar_or_mat(_fw, 1, "absdiff", "b", a->channels());
            cv::Mat out;
            if (b.mat) cv::absdiff(*a, *b.mat, out);
            else cv::absdiff(*a, b.scalar, out);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_bitwise_and(fwrap& _fw) {
        guard("bitwise_and", [&] {
            cv::Mat* a = image(_fw, 0, "bitwise_and", "a");
            ScalarOrMat b = parse_scalar_or_mat(_fw, 1, "bitwise_and", "b", a->channels());
            cv::Mat mask = optional_mask(_fw, 2, "bitwise_and", a->size());
            cv::Mat out;
            if (b.mat) cv::bitwise_and(*a, *b.mat, out, mask);
            else cv::bitwise_and(*a, b.scalar, out, mask);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_bitwise_or(fwrap& _fw) {
        guard("bitwise_or", [&] {
            cv::Mat* a = image(_fw, 0, "bitwise_or", "a");
            ScalarOrMat b = parse_scalar_or_mat(_fw, 1, "bitwise_or", "b", a->channels());
            cv::Mat mask = optional_mask(_fw, 2, "bitwise_or", a->size());
            cv::Mat out;
            if (b.mat) cv::bitwise_or(*a, *b.mat, out, mask);
            else cv::bitwise_or(*a, b.scalar, out, mask);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_bitwise_xor(fwrap& _fw) {
        guard("bitwise_xor", [&] {
            cv::Mat* a = image(_fw, 0, "bitwise_xor", "a");
            ScalarOrMat b = parse_scalar_or_mat(_fw, 1, "bitwise_xor", "b", a->channels());
            cv::Mat mask = optional_mask(_fw, 2, "bitwise_xor", a->size());
            cv::Mat out;
            if (b.mat) cv::bitwise_xor(*a, *b.mat, out, mask);
            else cv::bitwise_xor(*a, b.scalar, out, mask);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_bitwise_not(fwrap& _fw) {
        guard("bitwise_not", [&] {
            cv::Mat* a = image(_fw, 0, "bitwise_not", "img");
            cv::Mat mask = optional_mask(_fw, 1, "bitwise_not", a->size());
            cv::Mat out;
            cv::bitwise_not(*a, out, mask);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_blend(fwrap& _fw) {
        guard("blend", [&] {
            cv::Mat* a = image(_fw, 0, "blend", "a");
            cv::Mat* b = image(_fw, 1, "blend", "b");
            double alpha = number(_fw, 2, "blend", "alpha");
            if (alpha < 0 || alpha > 1)
                fail("blend", "alpha must be in 0..1", error_type::ArgError);
            cv::Mat out;
            cv::addWeighted(*a, alpha, *b, 1.0 - alpha, 0, out);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_multiply(fwrap& _fw) {
        guard("multiply", [&] {
            cv::Mat* a = image(_fw, 0, "multiply", "a");
            ScalarOrMat b = parse_scalar_or_mat(_fw, 1, "multiply", "b", a->channels());
            double scale = number_or(_fw, 2, "multiply", "scale", 1.0);
            int dtype = optional_depth(_fw, 3, "multiply", "dtype", -1);
            cv::Mat out;
            if (b.mat) cv::multiply(*a, *b.mat, out, scale, dtype);
            else cv::multiply(*a, b.scalar, out, scale, dtype);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_divide(fwrap& _fw) {
        guard("divide", [&] {
            cv::Mat* a = image(_fw, 0, "divide", "a");
            ScalarOrMat b = parse_scalar_or_mat(_fw, 1, "divide", "b", a->channels());
            double scale = number_or(_fw, 2, "divide", "scale", 1.0);
            int dtype = optional_depth(_fw, 3, "divide", "dtype", -1);
            cv::Mat out;
            if (b.mat) cv::divide(*a, *b.mat, out, scale, dtype);
            else cv::divide(*a, b.scalar, out, scale, dtype);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_convert_abs(fwrap& _fw) {
        guard("convert_abs", [&] {
            cv::Mat* m = image(_fw, 0, "convert_abs", "img");
            double alpha = number_or(_fw, 1, "convert_abs", "alpha", 1.0);
            double beta = number_or(_fw, 2, "convert_abs", "beta", 0.0);
            cv::Mat out;
            cv::convertScaleAbs(*m, out, alpha, beta);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_magnitude(fwrap& _fw) {
        guard("magnitude", [&] {
            cv::Mat* gx = image(_fw, 0, "magnitude", "gx");
            cv::Mat* gy = image(_fw, 1, "magnitude", "gy");
            if (gx->depth() != CV_32F && gx->depth() != CV_64F)
                fail("magnitude", "'gx' and 'gy' must be 32f or 64f", error_type::ArgError);
            if (gx->size() != gy->size() || gx->type() != gy->type())
                fail("magnitude", "'gx' and 'gy' must have the same size and type", error_type::ArgError);
            cv::Mat out;
            cv::magnitude(*gx, *gy, out);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_phase(fwrap& _fw) {
        guard("phase", [&] {
            cv::Mat* gx = image(_fw, 0, "phase", "gx");
            cv::Mat* gy = image(_fw, 1, "phase", "gy");
            if (gx->depth() != CV_32F && gx->depth() != CV_64F)
                fail("phase", "'gx' and 'gy' must be 32f or 64f", error_type::ArgError);
            if (gx->size() != gy->size() || gx->type() != gy->type())
                fail("phase", "'gx' and 'gy' must have the same size and type", error_type::ArgError);
            bool degrees = boolean_or(_fw, 2, "phase", "degrees", false);
            cv::Mat out;
            cv::phase(*gx, *gy, out, degrees);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_normalize(fwrap& _fw) {
        guard("normalize", [&] {
            cv::Mat* m = image(_fw, 0, "normalize", "img");
            double alpha = number_or(_fw, 1, "normalize", "alpha", 0.0);
            double beta = number_or(_fw, 2, "normalize", "beta", 255.0);
            int norm_type = norm_type_of(text_or(_fw, 3, "normalize", "norm_type", "minmax"), "normalize");
            int dtype = optional_depth(_fw, 4, "normalize", "dtype", -1);
            cv::Mat mask = optional_mask(_fw, 5, "normalize", m->size());
            if (!mask.empty() && m->channels() != 1)
                fail("normalize", "'mask' requires single-channel input", error_type::ArgError);
            cv::Mat out;
            cv::normalize(*m, out, alpha, beta, norm_type, dtype, mask);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_min(fwrap& _fw) {
        guard("min", [&] {
            cv::Mat* a = image(_fw, 0, "min", "a");
            ScalarOrMat b = parse_scalar_or_mat(_fw, 1, "min", "b", a->channels());
            cv::Mat out;
            if (b.mat) cv::min(*a, *b.mat, out);
            else cv::min(*a, b.scalar, out);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_max(fwrap& _fw) {
        guard("max", [&] {
            cv::Mat* a = image(_fw, 0, "max", "a");
            ScalarOrMat b = parse_scalar_or_mat(_fw, 1, "max", "b", a->channels());
            cv::Mat out;
            if (b.mat) cv::max(*a, *b.mat, out);
            else cv::max(*a, b.scalar, out);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_copy_masked(fwrap& _fw) {
        guard("copy_masked", [&] {
            cv::Mat* dst = image(_fw, 0, "copy_masked", "dst");
            ScalarOrMat src = parse_scalar_or_mat(_fw, 1, "copy_masked", "src", dst->channels());
            cv::Mat* mask = image(_fw, 2, "copy_masked", "mask");
            require_8uc1(*mask, "copy_masked", "mask");
            if (mask->size() != dst->size())
                fail("copy_masked", "'mask' size must match 'dst'", error_type::ArgError);
            cv::Mat out = dst->clone();
            if (src.mat) {
                if (src.mat->size() != dst->size() || src.mat->type() != dst->type())
                    fail("copy_masked", "'src' must have the same size and type as 'dst'", error_type::ArgError);
                src.mat->copyTo(out, *mask);
            } else {
                out.setTo(src.scalar, *mask);
            }
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_compare(fwrap& _fw) {
        guard("compare", [&] {
            cv::Mat* a = image(_fw, 0, "compare", "a");
            ScalarOrMat b = parse_scalar_or_mat(_fw, 1, "compare", "b", a->channels());
            int op = cmp_op_of(text(_fw, 2, "compare", "op").c_str(), "compare");
            cv::Mat out;
            if (b.mat) cv::compare(*a, *b.mat, out, op);
            else cv::compare(*a, b.scalar, out, op);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_add_weighted(fwrap& _fw) {
        guard("add_weighted", [&] {
            cv::Mat* a = image(_fw, 0, "add_weighted", "a");
            double alpha = number(_fw, 1, "add_weighted", "alpha");
            cv::Mat* b = image(_fw, 2, "add_weighted", "b");
            double beta = number(_fw, 3, "add_weighted", "beta");
            double gamma = number_or(_fw, 4, "add_weighted", "gamma", 0.0);
            int dtype = optional_depth(_fw, 5, "add_weighted", "dtype", -1);
            if (a->size() != b->size() || a->channels() != b->channels())
                fail("add_weighted", "'a' and 'b' must share size and channels", error_type::ArgError);
            cv::Mat out;
            cv::addWeighted(*a, alpha, *b, beta, gamma, out, dtype);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_sqrt(fwrap& _fw) {
        guard("sqrt", [&] {
            cv::Mat* m = image(_fw, 0, "sqrt", "img");
            if (m->depth() != CV_32F && m->depth() != CV_64F)
                fail("sqrt", "'img' must be 32f or 64f", error_type::ArgError);
            cv::Mat out;
            cv::sqrt(*m, out);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_pow(fwrap& _fw) {
        guard("pow", [&] {
            cv::Mat* m = image(_fw, 0, "pow", "img");
            double power = number(_fw, 1, "pow", "power");
            cv::Mat out;
            cv::pow(*m, power, out);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_log(fwrap& _fw) {
        guard("log", [&] {
            cv::Mat* m = image(_fw, 0, "log", "img");
            if (m->depth() != CV_32F && m->depth() != CV_64F)
                fail("log", "'img' must be 32f or 64f", error_type::ArgError);
            cv::Mat out;
            cv::log(*m, out);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_exp(fwrap& _fw) {
        guard("exp", [&] {
            cv::Mat* m = image(_fw, 0, "exp", "img");
            if (m->depth() != CV_32F && m->depth() != CV_64F)
                fail("exp", "'img' must be 32f or 64f", error_type::ArgError);
            cv::Mat out;
            cv::exp(*m, out);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    // --- debug view: the engine asks for a one-line summary and a displayable frame ---
    std::string view_desc(const alx::anyptr& _h) {
        try {
            cv::Mat* m = alx::anyptr_ex<cv::Mat>::as(_h);
            if (!m || m->empty()) return std::string();
            return std::to_string(m->cols) + "x" + std::to_string(m->rows) + " c" +
                   std::to_string(m->channels()) + " " + depth_name(m->depth());
        } catch (...) {
            return std::string();
        }
    }

    // displayable — 8-bit view of _m; alpha is dropped for the BMP encoder
    cv::Mat displayable(const cv::Mat& _m) {
        cv::Mat work;
        switch (_m.depth()) {
        case CV_8U: work = _m; break;
        case CV_8S: _m.convertTo(work, CV_8U, 1.0, 128.0); break;
        case CV_16U: _m.convertTo(work, CV_8U, 1.0 / 256.0); break;
        case CV_32F:
            if (cv::checkRange(_m, true)) {
                cv::normalize(_m, work, 0, 255, cv::NORM_MINMAX, CV_8U);
            } else {
                cv::Mat f = _m.clone();
                cv::patchNaNs(f, 0.0);
                cv::normalize(f, work, 0, 255, cv::NORM_MINMAX, CV_8U);
            }
            break;
        case CV_64F: {
            cv::Mat f;
            _m.convertTo(f, CV_32F);
            cv::patchNaNs(f, 0.0);
            cv::normalize(f, work, 0, 255, cv::NORM_MINMAX, CV_8U);
            break;
        }
        default: cv::normalize(_m, work, 0, 255, cv::NORM_MINMAX, CV_8U); break;
        }
        if (work.channels() == 4) cv::cvtColor(work, work, cv::COLOR_BGRA2BGR);
        return work;
    }

    alx::variant view_image(const alx::anyptr& _h) {
        try {
            cv::Mat* m = alx::anyptr_ex<cv::Mat>::as(_h);
            if (!m || m->empty()) return alx::variant();
            const int channels = m->channels();
            if (channels != 1 && channels != 3 && channels != 4) return alx::variant();
            // Cap preview dimensions so large frames stay within debugger IPC budgets.
            const int kMaxViewDim = 2048;
            const cv::Mat* src = m;
            cv::Mat resized;
            bool scaled = false;
            int max_side = (m->cols > m->rows) ? m->cols : m->rows;
            if (max_side > kMaxViewDim) {
                double ratio = static_cast<double>(kMaxViewDim) / static_cast<double>(max_side);
                int nw = static_cast<int>(std::lround(m->cols * ratio));
                int nh = static_cast<int>(std::lround(m->rows * ratio));
                if (nw < 1) nw = 1;
                if (nh < 1) nh = 1;
                cv::resize(*m, resized, cv::Size(nw, nh), 0, 0, cv::INTER_AREA);
                src = &resized;
                scaled = true;
            }
            cv::Mat show = displayable(*src);
            std::vector<unsigned char> buf;
            if (!cv::imencode(".bmp", show, buf)) return alx::variant();
            alx::varmap out;
            out["kind"] = alx::variant(std::string("image"));
            out["format"] = alx::variant(std::string("bmp"));
            out["data"] = alx::variant(alx::bytes(buf.data(), buf.size()));
            out["width"] = alx::variant(alx::int_64(show.cols));
            out["height"] = alx::variant(alx::int_64(show.rows));
            out["channels"] = alx::variant(alx::int_64(show.channels()));
            out["depth"] = alx::variant(std::string(depth_name(m->depth())));
            out["srcWidth"] = alx::variant(alx::int_64(m->cols));
            out["srcHeight"] = alx::variant(alx::int_64(m->rows));
            out["srcChannels"] = alx::variant(alx::int_64(channels));
            out["scaled"] = alx::variant(scaled);
            out["normalized"] = alx::variant(m->depth() != CV_8U);
            return alx::variant(std::move(out));
        } catch (...) {
            return alx::variant();
        }
    }

    std::string trace_desc(const alx::anyptr& _h) {
        try {
            Trace* t = alx::anyptr_ex<Trace>::as(_h);
            if (!t) return std::string();
            return std::to_string(t->origin_size().width) + "x" + std::to_string(t->origin_size().height) + " -> " +
                   std::to_string(t->size().width) + "x" + std::to_string(t->size().height);
        } catch (...) {
            return std::string();
        }
    }

    alx::variant trace_view(const alx::anyptr& _h) {
        try {
            Trace* t = alx::anyptr_ex<Trace>::as(_h);
            if (!t) return alx::variant();
            const cv::Matx33d& m = t->coord();
            char buf[512];
            int n = std::snprintf(
                buf, sizeof(buf),
                "origin: %dx%d\n"
                "size:   %dx%d\n"
                "bounds: %zu\n"
                "matrix:\n"
                "  [ %12.6f, %12.6f, %12.6f ]\n"
                "  [ %12.6f, %12.6f, %12.6f ]\n"
                "  [ %12.6f, %12.6f, %12.6f ]\n",
                t->origin_size().width, t->origin_size().height, t->size().width, t->size().height, t->bound_count(),
                m(0, 0), m(0, 1), m(0, 2), m(1, 0), m(1, 1), m(1, 2), m(2, 0), m(2, 1), m(2, 2));
            if (n < 0) return alx::variant();
            size_t len = static_cast<size_t>(n) < sizeof(buf) ? static_cast<size_t>(n) : sizeof(buf) - 1;
            alx::varmap out;
            out["kind"] = alx::variant(std::string("text"));
            out["format"] = alx::variant(std::string("plain"));
            out["data"] = alx::variant(alx::bytes(reinterpret_cast<const alx::uint_8*>(buf), len));
            return alx::variant(std::move(out));
        } catch (...) {
            return alx::variant();
        }
    }

} // namespace

extern "C"
#ifdef _WIN32
    __declspec(dllexport)
#elif defined(__GNUC__) || defined(__clang__)
    __attribute__((visibility("default")))
#endif
    void alexis_script_load(alx::script::fwrap& _fw) {
    cv::utils::logging::setLogLevel(cv::utils::logging::LOG_LEVEL_SILENT);
    _fw.bind(alx::anyptr_ex<cv::Mat>::rid, "cv::Mat", view_desc, view_image);
    _fw.bind(alx::anyptr_ex<axc_cv::Trace>::rid, "cv::Trace", trace_desc, trace_view);
    _fw.bind("imread", fn_imread);
    _fw.bind("imwrite", fn_imwrite);
    _fw.bind("imdecode", fn_imdecode);
    _fw.bind("imencode", fn_imencode);
    _fw.bind("create", fn_create);
    _fw.bind("clone", fn_clone);
    _fw.bind("get_pixel", fn_get_pixel);
    _fw.bind("set_pixel", fn_set_pixel);
    _fw.bind("xform", fn_xform);
    _fw.bind("map_point", fn_map_point);
    _fw.bind("inv_map_point", fn_inv_map_point);
    _fw.bind("info", fn_info);
    _fw.bind("version", fn_version);

    _fw.bind("resize", fn_resize, "geom");
    _fw.bind("crop", fn_crop, "geom");
    _fw.bind("rotate", fn_rotate, "geom");
    _fw.bind("flip", fn_flip, "geom");
    _fw.bind("transpose", fn_transpose, "geom");
    _fw.bind("warp_perspective", fn_warp_perspective, "geom");
    _fw.bind("get_affine_transform", fn_get_affine_transform, "geom");
    _fw.bind("warp_affine", fn_warp_affine, "geom");
    _fw.bind("remap", fn_remap, "geom");
    _fw.bind("warp_polar", fn_warp_polar, "geom");
    _fw.bind("copy_make_border", fn_copy_make_border, "geom");
    _fw.bind("hconcat", fn_hconcat, "geom");
    _fw.bind("vconcat", fn_vconcat, "geom");
    _fw.bind("paste", fn_paste, "geom");
    _fw.bind("get_perspective_transform", fn_get_perspective_transform, "geom");
    _fw.bind("transform_points", fn_transform_points, "geom");
    _fw.bind("perspective_transform", fn_perspective_transform, "geom");

    _fw.bind("cvt_color", fn_cvt_color, "color");
    _fw.bind("threshold", fn_threshold, "color");
    _fw.bind("split", fn_split, "color");
    _fw.bind("merge", fn_merge, "color");
    _fw.bind("convert", fn_convert, "color");
    _fw.bind("in_range", fn_in_range, "color");
    _fw.bind("adaptive_threshold", fn_adaptive_threshold, "color");
    _fw.bind("clahe", fn_clahe, "color");
    _fw.bind("lut", fn_lut, "color");
    _fw.bind("equalize_hist", fn_equalize_hist, "color");
    _fw.bind("apply_colormap", fn_apply_colormap, "color");

    _fw.bind("blur", fn_blur, "filter");
    _fw.bind("gaussian_blur", fn_gaussian_blur, "filter");
    _fw.bind("median_blur", fn_median_blur, "filter");
    _fw.bind("bilateral", fn_bilateral, "filter");
    _fw.bind("sobel", fn_sobel, "filter");
    _fw.bind("laplacian", fn_laplacian, "filter");
    _fw.bind("canny", fn_canny, "filter");
    _fw.bind("filter2d", fn_filter2d, "filter");
    _fw.bind("gabor_kernel", fn_gabor_kernel, "filter");
    _fw.bind("pyr_down", fn_pyr_down, "filter");
    _fw.bind("pyr_up", fn_pyr_up, "filter");
    _fw.bind("dft", fn_dft, "filter");
    _fw.bind("idft", fn_idft, "filter");
    _fw.bind("inpaint", fn_inpaint, "filter");
    _fw.bind("denoise_nlm", fn_denoise_nlm, "filter");
    _fw.bind("dft_shift", fn_dft_shift, "filter");
    _fw.bind("edge_preserving", fn_edge_preserving, "filter");
    _fw.bind("detail_enhance", fn_detail_enhance, "filter");
    _fw.bind("seamless_clone", fn_seamless_clone, "filter");

    _fw.bind("erode", fn_erode, "morph");
    _fw.bind("dilate", fn_dilate, "morph");
    _fw.bind("morphology", fn_morphology, "morph");
    _fw.bind("distance_transform", fn_distance_transform, "morph");
    _fw.bind("watershed", fn_watershed, "morph");
    _fw.bind("flood_fill", fn_flood_fill, "morph");
    _fw.bind("grabcut", fn_grabcut, "morph");

    _fw.bind("line", fn_line, "draw");
    _fw.bind("rect", fn_rect, "draw");
    _fw.bind("circle", fn_circle, "draw");
    _fw.bind("ellipse", fn_ellipse, "draw");
    _fw.bind("text", fn_text, "draw");
    _fw.bind("polylines", fn_polylines, "draw");
    _fw.bind("fill_poly", fn_fill_poly, "draw");
    _fw.bind("contours", fn_draw_contours, "draw");
    _fw.bind("marker", fn_marker, "draw");
    _fw.bind("arrowed_line", fn_arrowed_line, "draw");
    _fw.bind("text_size", fn_text_size, "draw");

    _fw.bind("add", fn_add, "arith");
    _fw.bind("subtract", fn_subtract, "arith");
    _fw.bind("absdiff", fn_absdiff, "arith");
    _fw.bind("bitwise_and", fn_bitwise_and, "arith");
    _fw.bind("bitwise_or", fn_bitwise_or, "arith");
    _fw.bind("bitwise_xor", fn_bitwise_xor, "arith");
    _fw.bind("bitwise_not", fn_bitwise_not, "arith");
    _fw.bind("blend", fn_blend, "arith");
    _fw.bind("multiply", fn_multiply, "arith");
    _fw.bind("divide", fn_divide, "arith");
    _fw.bind("convert_abs", fn_convert_abs, "arith");
    _fw.bind("magnitude", fn_magnitude, "arith");
    _fw.bind("phase", fn_phase, "arith");
    _fw.bind("normalize", fn_normalize, "arith");
    _fw.bind("min", fn_min, "arith");
    _fw.bind("max", fn_max, "arith");
    _fw.bind("copy_masked", fn_copy_masked, "arith");
    _fw.bind("compare", fn_compare, "arith");
    _fw.bind("add_weighted", fn_add_weighted, "arith");
    _fw.bind("sqrt", fn_sqrt, "arith");
    _fw.bind("pow", fn_pow, "arith");
    _fw.bind("log", fn_log, "arith");
    _fw.bind("exp", fn_exp, "arith");

    axc_cv::register_shape(_fw);
    axc_cv::register_stat(_fw);
    axc_cv::register_feat(_fw);
    axc_cv::register_calib(_fw);
    axc_cv::register_code(_fw);
}
