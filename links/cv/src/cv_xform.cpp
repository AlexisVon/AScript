#include "cv_xform.h"

#include <opencv2/imgproc.hpp>

#include <cmath>
#include <utility>

namespace axc_cv {

    namespace {

        cv::Matx33d mat2x3_to_3x3(const cv::Mat& _m) {
            return cv::Matx33d(_m.at<double>(0, 0), _m.at<double>(0, 1), _m.at<double>(0, 2),
                               _m.at<double>(1, 0), _m.at<double>(1, 1), _m.at<double>(1, 2), 0.0, 0.0, 1.0);
        }

        cv::Matx23d mat3x3_to_2x3(const cv::Matx33d& _m) {
            return cv::Matx23d(_m(0, 0), _m(0, 1), _m(0, 2), _m(1, 0), _m(1, 1), _m(1, 2));
        }

        bool apply_homography(const cv::Matx33d& _m, double _x, double _y, cv::Point2d& _out) {
            double w = _m(2, 0) * _x + _m(2, 1) * _y + _m(2, 2);
            if (std::fabs(w) < 1e-12) return false;
            _out.x = (_m(0, 0) * _x + _m(0, 1) * _y + _m(0, 2)) / w;
            _out.y = (_m(1, 0) * _x + _m(1, 1) * _y + _m(1, 2)) / w;
            return true;
        }

        bool is_perspective(const cv::Matx33d& _m) {
            const double eps = 1e-12;
            return std::fabs(_m(2, 0)) > eps || std::fabs(_m(2, 1)) > eps || std::fabs(_m(2, 2) - 1.0) > eps;
        }

        // Pixel centers span [0, W-1]; pixel coverage spans [-0.5, W-0.5].
        bool in_image_bounds(const cv::Point2d& _pt, const cv::Size& _sz) {
            const double eps = 1e-9;
            return _pt.x >= -0.5 - eps && _pt.x <= static_cast<double>(_sz.width) - 0.5 + eps &&
                   _pt.y >= -0.5 - eps && _pt.y <= static_cast<double>(_sz.height) - 0.5 + eps;
        }

    } // namespace

    // --- Trace ---

    Trace::Trace() : m_coord(cv::Matx33d::eye()), m_origin_size(0, 0), m_size(0, 0) {}

    Trace::Trace(const cv::Size& _origin_size)
        : m_coord(cv::Matx33d::eye()), m_origin_size(_origin_size), m_size(_origin_size) {}

    const cv::Matx33d& Trace::coord() const { return m_coord; }

    cv::Size Trace::origin_size() const { return m_origin_size; }

    cv::Size Trace::size() const { return m_size; }

    size_t Trace::bound_count() const { return m_bounds.size(); }

    void Trace::append(const cv::Matx33d& _step, const cv::Size& _new_size, bool _record_bound) {
        m_coord = _step * m_coord;
        m_size = _new_size;
        if (_record_bound) {
            StepBound sb;
            sb.coord = m_coord;
            sb.size = m_size;
            m_bounds.push_back(sb);
        }
    }

    void Trace::reset(const cv::Size& _size) {
        m_coord = cv::Matx33d::eye();
        m_origin_size = _size;
        m_size = _size;
        m_bounds.clear();
    }

    bool Trace::map_point(double _x, double _y, cv::Point2d& _out) const {
        if (!in_image_bounds(cv::Point2d(_x, _y), m_origin_size)) return false;
        for (size_t i = 0; i < m_bounds.size(); i++) {
            cv::Point2d mid;
            if (!apply_homography(m_bounds[i].coord, _x, _y, mid) || !in_image_bounds(mid, m_bounds[i].size))
                return false;
        }
        if (!apply_homography(m_coord, _x, _y, _out)) return false;
        return in_image_bounds(_out, m_size);
    }

    bool Trace::inv_map_point(double _x, double _y, cv::Point2d& _out) const {
        if (!in_image_bounds(cv::Point2d(_x, _y), m_size)) return false;
        double det = cv::determinant(m_coord);
        if (std::fabs(det) < 1e-12) return false;
        cv::Matx33d inv = m_coord.inv();
        if (!apply_homography(inv, _x, _y, _out)) return false;
        if (!in_image_bounds(_out, m_origin_size)) return false;
        for (size_t i = 0; i < m_bounds.size(); i++) {
            cv::Point2d mid;
            if (!apply_homography(m_bounds[i].coord, _out.x, _out.y, mid) || !in_image_bounds(mid, m_bounds[i].size))
                return false;
        }
        return true;
    }

    // --- Xform ---

    Xform::Xform(cv::Mat _mat)
        : m_base(std::move(_mat)), m_pending(cv::Matx33d::eye()), m_trace(cv::Size(m_base.cols, m_base.rows)),
          m_interp(cv::INTER_LINEAR), m_kind(PENDING_NONE), m_ortho(ORTHO_NONE) {}

    bool Xform::empty() const { return m_base.empty() || cols() <= 0 || rows() <= 0; }

    int Xform::cols() const { return m_trace.size().width; }

    int Xform::rows() const { return m_trace.size().height; }

    cv::Size Xform::size() const { return m_trace.size(); }

    cv::Size Xform::origin_size() const { return m_trace.origin_size(); }

    int Xform::channels() const { return m_base.channels(); }

    bool Xform::is_pending() const { return m_kind != PENDING_NONE; }

    const Trace& Xform::trace() const { return m_trace; }

    void Xform::crop(const cv::Rect& _rect) {
        cv::Matx33d step(1.0, 0.0, static_cast<double>(-_rect.x), 0.0, 1.0, static_cast<double>(-_rect.y), 0.0, 0.0,
                         1.0);
        cv::Size new_size(_rect.width, _rect.height);
        m_pending = step * m_pending;
        m_trace.append(step, new_size, true);
        if (m_kind == PENDING_NONE || m_kind == PENDING_CROP)
            m_kind = PENDING_CROP;
        else if (m_kind != PENDING_PERSPECTIVE)
            m_kind = PENDING_AFFINE;
        m_ortho = ORTHO_NONE;
    }

    void Xform::resize(const cv::Size& _size, int _interp) {
        cv::Size cur = m_trace.size();
        double sx = static_cast<double>(_size.width) / static_cast<double>(cur.width);
        double sy = static_cast<double>(_size.height) / static_cast<double>(cur.height);
        cv::Matx33d step(sx, 0.0, 0.5 * (sx - 1.0), 0.0, sy, 0.5 * (sy - 1.0), 0.0, 0.0, 1.0);
        m_pending = step * m_pending;
        m_trace.append(step, _size, false);
        m_interp = _interp;
        if (m_kind == PENDING_NONE)
            m_kind = PENDING_RESIZE;
        else if (m_kind != PENDING_PERSPECTIVE)
            m_kind = PENDING_AFFINE;
        m_ortho = ORTHO_NONE;
    }

    void Xform::rotate_ortho(int _rotate_code) {
        cv::Size cur = m_trace.size();
        cv::Matx33d step;
        cv::Size new_size = cur;
        OrthoOp op = ORTHO_NONE;
        if (_rotate_code == cv::ROTATE_90_CLOCKWISE) {
            step = cv::Matx33d(0.0, -1.0, static_cast<double>(cur.height - 1), 1.0, 0.0, 0.0, 0.0, 0.0, 1.0);
            new_size = cv::Size(cur.height, cur.width);
            op = ORTHO_ROT90;
        } else if (_rotate_code == cv::ROTATE_180) {
            step = cv::Matx33d(-1.0, 0.0, static_cast<double>(cur.width - 1), 0.0, -1.0,
                               static_cast<double>(cur.height - 1), 0.0, 0.0, 1.0);
            op = ORTHO_ROT180;
        } else {
            step = cv::Matx33d(0.0, 1.0, 0.0, -1.0, 0.0, static_cast<double>(cur.width - 1), 0.0, 0.0, 1.0);
            new_size = cv::Size(cur.height, cur.width);
            op = ORTHO_ROT270;
        }
        m_pending = step * m_pending;
        m_trace.append(step, new_size, false);
        if (m_kind == PENDING_NONE) {
            m_kind = PENDING_ORTHO;
            m_ortho = op;
        } else if (m_kind != PENDING_PERSPECTIVE) {
            m_kind = PENDING_AFFINE;
            m_ortho = ORTHO_NONE;
        }
    }

    void Xform::rotate(double _angle_deg, int _interp, const cv::Scalar& _fill) {
        cv::Size cur = m_trace.size();
        cv::Point2f center(static_cast<float>(cur.width - 1) * 0.5f, static_cast<float>(cur.height - 1) * 0.5f);
        // Negate angle so positive degrees rotate clockwise, matching rotate(90).
        cv::Mat rot2x3 = cv::getRotationMatrix2D(center, -_angle_deg, 1.0);
        cv::Matx33d step = mat2x3_to_3x3(rot2x3);
        m_pending = step * m_pending;
        m_trace.append(step, cur, true);
        m_interp = _interp;
        m_fill = _fill;
        if (m_kind != PENDING_PERSPECTIVE) m_kind = PENDING_AFFINE;
        m_ortho = ORTHO_NONE;
    }

    void Xform::flip(int _flip_code) {
        cv::Size cur = m_trace.size();
        cv::Matx33d step;
        OrthoOp op = ORTHO_NONE;
        if (_flip_code == 0) {
            step = cv::Matx33d(1.0, 0.0, 0.0, 0.0, -1.0, static_cast<double>(cur.height - 1), 0.0, 0.0, 1.0);
            op = ORTHO_FLIP_X;
        } else if (_flip_code == 1) {
            step = cv::Matx33d(-1.0, 0.0, static_cast<double>(cur.width - 1), 0.0, 1.0, 0.0, 0.0, 0.0, 1.0);
            op = ORTHO_FLIP_Y;
        } else {
            step = cv::Matx33d(-1.0, 0.0, static_cast<double>(cur.width - 1), 0.0, -1.0,
                               static_cast<double>(cur.height - 1), 0.0, 0.0, 1.0);
            op = ORTHO_FLIP_BOTH;
        }
        m_pending = step * m_pending;
        m_trace.append(step, cur, false);
        if (m_kind == PENDING_NONE) {
            m_kind = PENDING_ORTHO;
            m_ortho = op;
        } else if (m_kind != PENDING_PERSPECTIVE) {
            m_kind = PENDING_AFFINE;
            m_ortho = ORTHO_NONE;
        }
    }

    void Xform::transpose() {
        cv::Size cur = m_trace.size();
        cv::Matx33d step(0.0, 1.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0);
        cv::Size new_size(cur.height, cur.width);
        m_pending = step * m_pending;
        m_trace.append(step, new_size, false);
        if (m_kind == PENDING_NONE) {
            m_kind = PENDING_ORTHO;
            m_ortho = ORTHO_TRANSPOSE;
        } else if (m_kind != PENDING_PERSPECTIVE) {
            m_kind = PENDING_AFFINE;
            m_ortho = ORTHO_NONE;
        }
    }

    void Xform::affine(const cv::Matx33d& _M, const cv::Size& _size, int _interp, const cv::Scalar& _fill) {
        m_pending = _M * m_pending;
        m_trace.append(_M, _size, true);
        m_interp = _interp;
        m_fill = _fill;
        if (m_kind != PENDING_PERSPECTIVE) m_kind = PENDING_AFFINE;
        m_ortho = ORTHO_NONE;
    }

    void Xform::perspective(const cv::Matx33d& _H, const cv::Size& _size, int _interp, const cv::Scalar& _fill) {
        m_pending = _H * m_pending;
        m_trace.append(_H, _size, true);
        m_interp = _interp;
        m_fill = _fill;
        m_kind = PENDING_PERSPECTIVE;
        m_ortho = ORTHO_NONE;
    }

    cv::Mat Xform::commit() {
        if (m_kind != PENDING_NONE) {
            m_base = render_pending();
            m_pending = cv::Matx33d::eye();
            m_kind = PENDING_NONE;
            m_ortho = ORTHO_NONE;
        }
        return m_base.clone();
    }

    cv::Mat Xform::apply_to(const cv::Mat& _src) const {
        cv::Mat out;
        if (is_perspective(m_trace.coord())) {
            cv::warpPerspective(_src, out, m_trace.coord(), m_trace.size(), m_interp, cv::BORDER_CONSTANT, m_fill);
        } else {
            cv::warpAffine(_src, out, mat3x3_to_2x3(m_trace.coord()), m_trace.size(), m_interp, cv::BORDER_CONSTANT,
                           m_fill);
        }
        return out;
    }

    void Xform::reset(cv::Mat _mat) {
        m_base = std::move(_mat);
        m_pending = cv::Matx33d::eye();
        m_trace.reset(cv::Size(m_base.cols, m_base.rows));
        m_interp = cv::INTER_LINEAR;
        m_fill = cv::Scalar();
        m_kind = PENDING_NONE;
        m_ortho = ORTHO_NONE;
    }

    void Xform::reset_coord() { m_trace.reset(m_trace.size()); }

    cv::Mat Xform::rotate_mat(const cv::Mat& _src, double _angle_deg, int _interp, const cv::Scalar& _fill,
                              int _border) {
        cv::Point2f center(static_cast<float>(_src.cols - 1) * 0.5f, static_cast<float>(_src.rows - 1) * 0.5f);
        cv::Mat rot2x3 = cv::getRotationMatrix2D(center, -_angle_deg, 1.0);
        cv::Mat out;
        cv::warpAffine(_src, out, rot2x3, _src.size(), _interp, _border, _fill);
        return out;
    }

    cv::Mat Xform::render_pending() const {
        cv::Mat out;
        cv::Size dst = m_trace.size();
        switch (m_kind) {
        case PENDING_CROP: {
            int x = static_cast<int>(std::lround(-m_pending(0, 2)));
            int y = static_cast<int>(std::lround(-m_pending(1, 2)));
            out = m_base(cv::Rect(x, y, dst.width, dst.height)).clone();
            break;
        }
        case PENDING_RESIZE:
            cv::resize(m_base, out, dst, 0, 0, m_interp);
            break;
        case PENDING_ORTHO:
            switch (m_ortho) {
            case ORTHO_ROT90: cv::rotate(m_base, out, cv::ROTATE_90_CLOCKWISE); break;
            case ORTHO_ROT180: cv::rotate(m_base, out, cv::ROTATE_180); break;
            case ORTHO_ROT270: cv::rotate(m_base, out, cv::ROTATE_90_COUNTERCLOCKWISE); break;
            case ORTHO_FLIP_X: cv::flip(m_base, out, 0); break;
            case ORTHO_FLIP_Y: cv::flip(m_base, out, 1); break;
            case ORTHO_FLIP_BOTH: cv::flip(m_base, out, -1); break;
            case ORTHO_TRANSPOSE: cv::transpose(m_base, out); break;
            default: out = m_base.clone(); break;
            }
            break;
        case PENDING_AFFINE:
            cv::warpAffine(m_base, out, mat3x3_to_2x3(m_pending), dst, m_interp, cv::BORDER_CONSTANT, m_fill);
            break;
        case PENDING_PERSPECTIVE:
            cv::warpPerspective(m_base, out, m_pending, dst, m_interp, cv::BORDER_CONSTANT, m_fill);
            break;
        default:
            out = m_base.clone();
            break;
        }
        return out;
    }

} // namespace axc_cv
