#pragma once

#include "ascript.h"

#include <opencv2/core.hpp>

#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace axc_cv {

    using alx::script::error_type;
    using alx::script::fwrap;
    using alx::script::script_exception;

    [[noreturn]] inline void fail(const char* _fn, const std::string& _msg,
                                  error_type _type = error_type::RuntimeError) {
        throw script_exception(_type, std::string("cv.") + _fn + ": " + _msg);
    }

    template <typename F>
    inline void guard(const char* _fn, F&& _body) {
        try {
            _body();
        } catch (const script_exception&) {
            throw;
        } catch (const cv::Exception& _e) {
            fail(_fn, _e.what());
        }
    }

    inline alx::variant& req(fwrap& _fw, size_t _i, const char* _fn, const char* _name) {
        if (_i >= _fw.size())
            fail(_fn, std::string("missing argument '") + _name + "'", error_type::ArgError);
        return _fw[_i];
    }

    inline std::int64_t integer(fwrap& _fw, size_t _i, const char* _fn, const char* _name) {
        const alx::variant& v = req(_fw, _i, _fn, _name);
        if (!v.is<alx::int_64>())
            fail(_fn, std::string("'") + _name + "' expected int", error_type::TypeError);
        return v.to<alx::int_64>();
    }

    inline double number(fwrap& _fw, size_t _i, const char* _fn, const char* _name) {
        const alx::variant& v = req(_fw, _i, _fn, _name);
        if (v.is<double>()) return v.to<double>();
        if (v.is<alx::int_64>()) return static_cast<double>(v.to<alx::int_64>());
        fail(_fn, std::string("'") + _name + "' expected number", error_type::TypeError);
    }

    inline bool boolean(fwrap& _fw, size_t _i, const char* _fn, const char* _name) {
        const alx::variant& v = req(_fw, _i, _fn, _name);
        if (!v.is<bool>())
            fail(_fn, std::string("'") + _name + "' expected bool", error_type::TypeError);
        return v.to<bool>();
    }

    inline bool boolean_or(fwrap& _fw, size_t _i, const char* _fn, const char* _name, bool _def) {
        return _i < _fw.size() ? boolean(_fw, _i, _fn, _name) : _def;
    }

    inline const std::string& text(fwrap& _fw, size_t _i, const char* _fn, const char* _name) {
        const alx::variant& v = req(_fw, _i, _fn, _name);
        if (!v.is<std::string>())
            fail(_fn, std::string("'") + _name + "' expected string", error_type::TypeError);
        return v.to<std::string>();
    }

    inline const alx::bytes& bytes_arg(fwrap& _fw, size_t _i, const char* _fn, const char* _name) {
        const alx::variant& v = req(_fw, _i, _fn, _name);
        if (!v.is<alx::bytes>())
            fail(_fn, std::string("'") + _name + "' expected bytes", error_type::TypeError);
        return v.to<alx::bytes>();
    }

    inline std::int64_t integer_or(fwrap& _fw, size_t _i, const char* _fn, const char* _name, std::int64_t _def) {
        return _i < _fw.size() ? integer(_fw, _i, _fn, _name) : _def;
    }

    inline int positive_int(fwrap& _fw, size_t _i, const char* _fn, const char* _name) {
        std::int64_t v = integer(_fw, _i, _fn, _name);
        if (v <= 0 || v > INT_MAX)
            fail(_fn, std::string("'") + _name + "' out of range", error_type::ArgError);
        return static_cast<int>(v);
    }

    inline int positive_int_or(fwrap& _fw, size_t _i, const char* _fn, const char* _name, int _def) {
        return _i < _fw.size() ? positive_int(_fw, _i, _fn, _name) : _def;
    }

    inline int dimension(fwrap& _fw, size_t _i, const char* _fn, const char* _name) {
        return positive_int(_fw, _i, _fn, _name);
    }

    inline double number_or(fwrap& _fw, size_t _i, const char* _fn, const char* _name, double _def) {
        return _i < _fw.size() ? number(_fw, _i, _fn, _name) : _def;
    }

    inline const char* text_or(fwrap& _fw, size_t _i, const char* _fn, const char* _name, const char* _def) {
        return _i < _fw.size() ? text(_fw, _i, _fn, _name).c_str() : _def;
    }

    inline cv::Mat* image(fwrap& _fw, size_t _i, const char* _fn, const char* _name) {
        alx::variant& v = req(_fw, _i, _fn, _name);
        if (!v.is<alx::anyptr>())
            fail(_fn, std::string("'") + _name + "' expected image handle", error_type::TypeError);
        cv::Mat* m = alx::anyptr_ex<cv::Mat>::as(v.to<alx::anyptr>());
        if (!m)
            fail(_fn, std::string("'") + _name + "' is not a cv image handle", error_type::TypeError);
        if (m->empty())
            fail(_fn, std::string("'") + _name + "' is an empty image");
        return m;
    }

    inline alx::variant wrap(cv::Mat&& _m) {
        return alx::variant(alx::anyptr_ex<cv::Mat>::make_ref(new cv::Mat(std::move(_m))));
    }

    inline double num_val(const alx::variant& _v, const char* _fn, const char* _name) {
        double d = 0.0;
        if (_v.is<double>()) d = _v.to<double>();
        else if (_v.is<alx::int_64>()) d = static_cast<double>(_v.to<alx::int_64>());
        else fail(_fn, std::string("'") + _name + "' expected number", error_type::TypeError);
        if (!std::isfinite(d))
            fail(_fn, std::string("'") + _name + "' must be finite", error_type::ArgError);
        return d;
    }

    inline cv::Point2f parse_point_2f(const alx::variant& _v, const char* _fn, const char* _name) {
        if (!_v.is<alx::varvec>())
            fail(_fn, std::string("'") + _name + "' element expected [x, y]", error_type::TypeError);
        const alx::varvec& pt = _v.to<alx::varvec>();
        if (pt.size() != 2)
            fail(_fn, std::string("'") + _name + "' point must have 2 coordinates", error_type::ArgError);
        float fx = static_cast<float>(num_val(pt[0], _fn, _name));
        float fy = static_cast<float>(num_val(pt[1], _fn, _name));
        if (!std::isfinite(fx) || !std::isfinite(fy))
            fail(_fn, std::string("'") + _name + "' coordinate out of float range", error_type::ArgError);
        return cv::Point2f(fx, fy);
    }

    inline cv::Point parse_point_2i(const alx::variant& _v, const char* _fn, const char* _name) {
        if (!_v.is<alx::varvec>())
            fail(_fn, std::string("'") + _name + "' element expected [x, y]", error_type::TypeError);
        const alx::varvec& pt = _v.to<alx::varvec>();
        if (pt.size() != 2)
            fail(_fn, std::string("'") + _name + "' point must have 2 coordinates", error_type::ArgError);
        double x = num_val(pt[0], _fn, _name);
        double y = num_val(pt[1], _fn, _name);
        const double lo = static_cast<double>(INT_MIN);
        const double hi = static_cast<double>(INT_MAX);
        if (x < lo || x > hi || y < lo || y > hi)
            fail(_fn, std::string("'") + _name + "' coordinate out of range", error_type::ArgError);
        long long ix = std::llround(x);
        long long iy = std::llround(y);
        if (ix < INT_MIN || ix > INT_MAX || iy < INT_MIN || iy > INT_MAX)
            fail(_fn, std::string("'") + _name + "' coordinate out of range", error_type::ArgError);
        return cv::Point(static_cast<int>(ix), static_cast<int>(iy));
    }

    inline std::vector<cv::Point2f> parse_points_2f(const alx::variant& _v, const char* _fn,
                                                    const char* _name, size_t _min_pts) {
        if (!_v.is<alx::varvec>())
            fail(_fn, std::string("'") + _name + "' expected vec of [x, y]", error_type::TypeError);
        const alx::varvec& arr = _v.to<alx::varvec>();
        if (arr.size() < _min_pts)
            fail(_fn, std::string("'") + _name + "' needs at least " + std::to_string(_min_pts) + " points",
                 error_type::ArgError);
        std::vector<cv::Point2f> out;
        out.reserve(arr.size());
        for (const alx::variant& elem : arr) out.push_back(parse_point_2f(elem, _fn, _name));
        return out;
    }

    inline std::vector<cv::Point> parse_points_2i(const alx::variant& _v, const char* _fn,
                                                  const char* _name, size_t _min_pts) {
        if (!_v.is<alx::varvec>())
            fail(_fn, std::string("'") + _name + "' expected vec of [x, y]", error_type::TypeError);
        const alx::varvec& arr = _v.to<alx::varvec>();
        if (arr.size() < _min_pts)
            fail(_fn, std::string("'") + _name + "' needs at least " + std::to_string(_min_pts) + " points",
                 error_type::ArgError);
        std::vector<cv::Point> out;
        out.reserve(arr.size());
        for (const alx::variant& elem : arr) out.push_back(parse_point_2i(elem, _fn, _name));
        return out;
    }

    // Accepts either a single polygon [[x, y], ...] or a list of polygons [[[x, y], ...], ...].
    inline std::vector<std::vector<cv::Point>> parse_poly_list_2i(fwrap& _fw, size_t _i, const char* _fn,
                                                                  const char* _name, size_t _min_pts) {
        const alx::variant& v = req(_fw, _i, _fn, _name);
        if (!v.is<alx::varvec>())
            fail(_fn, std::string("'") + _name + "' expected vec", error_type::TypeError);
        const alx::varvec& arr = v.to<alx::varvec>();
        if (arr.empty())
            fail(_fn, std::string("'") + _name + "' must not be empty", error_type::ArgError);
        if (!arr[0].is<alx::varvec>())
            fail(_fn, std::string("'") + _name + "' element expected point or polygon", error_type::TypeError);
        const alx::varvec& first = arr[0].to<alx::varvec>();
        if (first.empty())
            fail(_fn, std::string("'") + _name + "' polygon must not be empty", error_type::ArgError);

        std::vector<std::vector<cv::Point>> polys;
        if (first[0].is<alx::varvec>()) {
            polys.reserve(arr.size());
            for (const alx::variant& poly : arr) polys.push_back(parse_points_2i(poly, _fn, _name, _min_pts));
        } else {
            polys.push_back(parse_points_2i(v, _fn, _name, _min_pts));
        }
        return polys;
    }

    inline void require_8uc1(const cv::Mat& _m, const char* _fn, const char* _name) {
        if (_m.type() != CV_8UC1)
            fail(_fn, std::string("'") + _name + "' must be 8u single-channel", error_type::ArgError);
    }

    inline int depth_of(const std::string& _s, const char* _fn) {
        if (_s == "8u") return CV_8U;
        if (_s == "8s") return CV_8S;
        if (_s == "16u") return CV_16U;
        if (_s == "16s") return CV_16S;
        if (_s == "32s") return CV_32S;
        if (_s == "32f") return CV_32F;
        if (_s == "64f") return CV_64F;
        fail(_fn, "unknown depth '" + _s + "'", error_type::ArgError);
    }

    inline int optional_depth(fwrap& _fw, size_t _i, const char* _fn, const char* _name, int _def = -1) {
        if (_i >= _fw.size() || _fw[_i].null()) return _def;
        const std::string& s = text(_fw, _i, _fn, _name);
        return s.empty() ? _def : depth_of(s, _fn);
    }

    inline int border_mode_of(const char* _s, const char* _fn) {
        if (std::strcmp(_s, "constant") == 0) return cv::BORDER_CONSTANT;
        if (std::strcmp(_s, "replicate") == 0) return cv::BORDER_REPLICATE;
        if (std::strcmp(_s, "reflect") == 0) return cv::BORDER_REFLECT;
        if (std::strcmp(_s, "reflect101") == 0) return cv::BORDER_REFLECT_101;
        if (std::strcmp(_s, "wrap") == 0) return cv::BORDER_WRAP;
        fail(_fn, std::string("unknown border mode '") + _s + "'", error_type::ArgError);
    }

    inline cv::Mat optional_mask(fwrap& _fw, size_t _i, const char* _fn, const cv::Size& _expected) {
        if (_i >= _fw.size() || _fw[_i].null()) return cv::Mat();
        cv::Mat* mask = image(_fw, _i, _fn, "mask");
        require_8uc1(*mask, _fn, "mask");
        if (mask->size() != _expected)
            fail(_fn, "'mask' size must match input image", error_type::ArgError);
        return *mask;
    }

    struct ScalarOrMat {
        const cv::Mat* mat = nullptr;
        cv::Scalar scalar;
    };

    inline ScalarOrMat parse_scalar_or_mat(fwrap& _fw, size_t _i, const char* _fn, const char* _name, int _channels) {
        alx::variant& v = req(_fw, _i, _fn, _name);
        ScalarOrMat out;
        if (v.is<alx::anyptr>()) {
            out.mat = image(_fw, _i, _fn, _name);
            return out;
        }
        if (v.is<alx::int_64>() || v.is<double>()) {
            if (_channels > 4)
                fail(_fn, std::string("'") + _name + "' scalar requires 1..4 channel image", error_type::ArgError);
            out.scalar = cv::Scalar::all(num_val(v, _fn, _name));
            return out;
        }
        if (v.is<alx::varvec>()) {
            const alx::varvec& arr = v.to<alx::varvec>();
            if (_channels > 4)
                fail(_fn, std::string("'") + _name + "' scalar vec requires 1..4 channel image", error_type::ArgError);
            if (static_cast<int>(arr.size()) != _channels)
                fail(_fn, std::string("'") + _name + "' vec length must match image channels", error_type::ArgError);
            for (int c = 0; c < _channels; c++) out.scalar[c] = num_val(arr[c], _fn, _name);
            return out;
        }
        fail(_fn, std::string("'") + _name + "' expected image handle, number, or vec", error_type::TypeError);
    }

    void register_shape(fwrap& _fw);
    void register_stat(fwrap& _fw);
    void register_feat(fwrap& _fw);
    void register_calib(fwrap& _fw);
    void register_code(fwrap& _fw);

} // namespace axc_cv
