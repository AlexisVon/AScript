#pragma once

#include <opencv2/core.hpp>

#include <vector>

namespace axc_cv {

    // Lightweight pixel-free coordinate trace with intermediate valid-region bounds.
    class Trace {
    public:
        struct StepBound {
            cv::Matx33d coord;
            cv::Size size;
        };

        Trace();
        explicit Trace(const cv::Size& _origin_size);

        const cv::Matx33d& coord() const;
        cv::Size origin_size() const;
        cv::Size size() const;
        size_t bound_count() const;

        void append(const cv::Matx33d& _step, const cv::Size& _new_size, bool _record_bound);
        void reset(const cv::Size& _size);

        bool map_point(double _x, double _y, cv::Point2d& _out) const;
        bool inv_map_point(double _x, double _y, cv::Point2d& _out) const;

    private:
        cv::Matx33d m_coord;
        cv::Size m_origin_size;
        cv::Size m_size;
        std::vector<StepBound> m_bounds;
    };

    // Stateful area context for chained geometric transforms over a cv::Mat.
    class Xform {
    public:
        enum PendingKind {
            PENDING_NONE = 0,
            PENDING_CROP,
            PENDING_RESIZE,
            PENDING_ORTHO,
            PENDING_AFFINE,
            PENDING_PERSPECTIVE
        };

        enum OrthoOp {
            ORTHO_NONE = 0,
            ORTHO_ROT90,
            ORTHO_ROT180,
            ORTHO_ROT270,
            ORTHO_FLIP_X,
            ORTHO_FLIP_Y,
            ORTHO_FLIP_BOTH,
            ORTHO_TRANSPOSE
        };

        explicit Xform(cv::Mat _mat);

        bool empty() const;
        int cols() const;
        int rows() const;
        cv::Size size() const;
        cv::Size origin_size() const;
        int channels() const;
        bool is_pending() const;
        const Trace& trace() const;

        void crop(const cv::Rect& _rect);
        void resize(const cv::Size& _size, int _interp);
        void rotate_ortho(int _rotate_code);
        void rotate(double _angle_deg, int _interp, const cv::Scalar& _fill);
        void flip(int _flip_code);
        void transpose();
        void affine(const cv::Matx33d& _M, const cv::Size& _size, int _interp, const cv::Scalar& _fill);
        void perspective(const cv::Matx33d& _H, const cv::Size& _size, int _interp, const cv::Scalar& _fill);

        // Materialize pending transforms into internal cache and return an isolated cv::Mat.
        cv::Mat commit();
        // Apply accumulated transform to another image without mutating this Xform.
        cv::Mat apply_to(const cv::Mat& _src) const;
        void reset(cv::Mat _mat);
        void reset_coord();

        static cv::Mat rotate_mat(const cv::Mat& _src, double _angle_deg, int _interp, const cv::Scalar& _fill,
                                  int _border = cv::BORDER_CONSTANT);

    private:
        cv::Mat render_pending() const;

        cv::Mat m_base;
        cv::Matx33d m_pending;
        Trace m_trace;
        int m_interp;
        cv::Scalar m_fill;
        PendingKind m_kind;
        OrthoOp m_ortho;
    };

} // namespace axc_cv
