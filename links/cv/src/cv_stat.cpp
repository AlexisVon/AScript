#include "cv_util.h"

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace {

    using namespace axc_cv;

    void require_1ch(const cv::Mat& _m, const char* _fn, const char* _name) {
        if (_m.channels() != 1)
            fail(_fn, std::string("'") + _name + "' must be single-channel", error_type::ArgError);
    }

    int hist_method_of(const char* _s, const char* _fn) {
        if (std::strcmp(_s, "correl") == 0) return cv::HISTCMP_CORREL;
        if (std::strcmp(_s, "chisqr") == 0) return cv::HISTCMP_CHISQR;
        if (std::strcmp(_s, "intersect") == 0) return cv::HISTCMP_INTERSECT;
        if (std::strcmp(_s, "bhattacharyya") == 0) return cv::HISTCMP_BHATTACHARYYA;
        if (std::strcmp(_s, "chisqr_alt") == 0) return cv::HISTCMP_CHISQR_ALT;
        if (std::strcmp(_s, "kl_div") == 0) return cv::HISTCMP_KL_DIV;
        fail(_fn, std::string("unknown hist compare method '") + _s + "'", error_type::ArgError);
    }

    int reduce_op_of(const char* _s, const char* _fn) {
        if (std::strcmp(_s, "sum") == 0) return cv::REDUCE_SUM;
        if (std::strcmp(_s, "avg") == 0) return cv::REDUCE_AVG;
        if (std::strcmp(_s, "max") == 0) return cv::REDUCE_MAX;
        if (std::strcmp(_s, "min") == 0) return cv::REDUCE_MIN;
        fail(_fn, std::string("unknown reduce op '") + _s + "'", error_type::ArgError);
    }

    cv::Mat parse_hist_vec(fwrap& _fw, size_t _i, const char* _fn, const char* _name) {
        const alx::variant& v = req(_fw, _i, _fn, _name);
        if (!v.is<alx::varvec>())
            fail(_fn, std::string("'") + _name + "' expected vec of numbers", error_type::TypeError);
        const alx::varvec& arr = v.to<alx::varvec>();
        if (arr.empty())
            fail(_fn, std::string("'") + _name + "' must not be empty", error_type::ArgError);
        cv::Mat h(static_cast<int>(arr.size()), 1, CV_32FC1);
        for (size_t i = 0; i < arr.size(); i++)
            h.at<float>(static_cast<int>(i), 0) = static_cast<float>(num_val(arr[i], _fn, _name));
        return h;
    }

    void fn_mean_std(fwrap& _fw) {
        guard("mean_std", [&] {
            cv::Mat* m = image(_fw, 0, "mean_std", "img");
            if (m->channels() > 4)
                fail("mean_std", "'img' must have 1..4 channels", error_type::ArgError);
            cv::Mat mask = optional_mask(_fw, 1, "mean_std", m->size());

            cv::Scalar mean, stddev;
            cv::meanStdDev(*m, mean, stddev, mask);

            int cn = m->channels();
            alx::varvec mv, sv;
            mv.reserve(static_cast<size_t>(cn));
            sv.reserve(static_cast<size_t>(cn));
            for (int c = 0; c < cn; c++) {
                mv.push_back(alx::variant(mean[c]));
                sv.push_back(alx::variant(stddev[c]));
            }

            alx::varmap out;
            out["mean"] = alx::variant(std::move(mv));
            out["std"] = alx::variant(std::move(sv));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_min_max_loc(fwrap& _fw) {
        guard("min_max_loc", [&] {
            cv::Mat* m = image(_fw, 0, "min_max_loc", "img");
            require_1ch(*m, "min_max_loc", "img");
            cv::Mat mask = optional_mask(_fw, 1, "min_max_loc", m->size());

            double min_val = 0.0, max_val = 0.0;
            cv::Point min_loc, max_loc;
            cv::minMaxLoc(*m, &min_val, &max_val, &min_loc, &max_loc, mask);

            alx::varvec min_xy;
            min_xy.push_back(alx::variant(static_cast<alx::int_64>(min_loc.x)));
            min_xy.push_back(alx::variant(static_cast<alx::int_64>(min_loc.y)));
            alx::varvec max_xy;
            max_xy.push_back(alx::variant(static_cast<alx::int_64>(max_loc.x)));
            max_xy.push_back(alx::variant(static_cast<alx::int_64>(max_loc.y)));

            alx::varmap out;
            out["min_val"] = alx::variant(min_val);
            out["max_val"] = alx::variant(max_val);
            out["min_loc"] = alx::variant(std::move(min_xy));
            out["max_loc"] = alx::variant(std::move(max_xy));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_count_nonzero(fwrap& _fw) {
        guard("count_nonzero", [&] {
            cv::Mat* m = image(_fw, 0, "count_nonzero", "img");
            require_1ch(*m, "count_nonzero", "img");
            _fw.freturn(alx::variant(static_cast<alx::int_64>(cv::countNonZero(*m))));
        });
    }

    void fn_find_nonzero(fwrap& _fw) {
        guard("find_nonzero", [&] {
            cv::Mat* m = image(_fw, 0, "find_nonzero", "img");
            require_1ch(*m, "find_nonzero", "img");

            std::vector<cv::Point> pts;
            cv::findNonZero(*m, pts);

            alx::varvec out;
            out.reserve(pts.size());
            for (const cv::Point& p : pts) {
                alx::varvec xy;
                xy.reserve(2);
                xy.push_back(alx::variant(static_cast<alx::int_64>(p.x)));
                xy.push_back(alx::variant(static_cast<alx::int_64>(p.y)));
                out.push_back(alx::variant(std::move(xy)));
            }
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_hist(fwrap& _fw) {
        guard("hist", [&] {
            cv::Mat* m = image(_fw, 0, "hist", "img");
            if (m->depth() != CV_8U && m->depth() != CV_16U && m->depth() != CV_32F)
                fail("hist", "'img' depth must be 8u, 16u, or 32f", error_type::ArgError);

            int bins = positive_int_or(_fw, 1, "hist", "bins", 256);
            float range_vals[2] = {0.0f, 256.0f};
            if (_fw.size() > 2 && !_fw[2].null()) {
                if (!_fw[2].is<alx::varvec>())
                    fail("hist", "'range' expected [lo, hi]", error_type::TypeError);
                const alx::varvec& rv = _fw[2].to<alx::varvec>();
                if (rv.size() != 2)
                    fail("hist", "'range' must have 2 elements [lo, hi]", error_type::ArgError);
                double lo = num_val(rv[0], "hist", "range");
                double hi = num_val(rv[1], "hist", "range");
                if (lo >= hi)
                    fail("hist", "'range' requires lo < hi", error_type::ArgError);
                range_vals[0] = static_cast<float>(lo);
                range_vals[1] = static_cast<float>(hi);
            }
            std::int64_t ch_i = integer_or(_fw, 3, "hist", "channel", 0);
            if (ch_i < 0 || ch_i >= m->channels())
                fail("hist", "'channel' out of range", error_type::ArgError);
            cv::Mat mask = optional_mask(_fw, 4, "hist", m->size());

            int ch = static_cast<int>(ch_i);
            const float* ranges[] = {range_vals};
            cv::Mat hist_mat;
            cv::calcHist(m, 1, &ch, mask, hist_mat, 1, &bins, ranges, true, false);

            alx::varvec out;
            out.reserve(static_cast<size_t>(bins));
            for (int i = 0; i < bins; i++) out.push_back(alx::variant(static_cast<double>(hist_mat.at<float>(i, 0))));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_compare_hist(fwrap& _fw) {
        guard("compare_hist", [&] {
            cv::Mat h1 = parse_hist_vec(_fw, 0, "compare_hist", "h1");
            cv::Mat h2 = parse_hist_vec(_fw, 1, "compare_hist", "h2");
            if (h1.rows != h2.rows)
                fail("compare_hist", "'h1' and 'h2' must have the same length", error_type::ArgError);
            int method = hist_method_of(text_or(_fw, 2, "compare_hist", "method", "correl"), "compare_hist");
            double res = cv::compareHist(h1, h2, method);
            _fw.freturn(alx::variant(res));
        });
    }

    void fn_reduce(fwrap& _fw) {
        guard("reduce", [&] {
            cv::Mat* m = image(_fw, 0, "reduce", "img");
            std::int64_t dim = integer(_fw, 1, "reduce", "dim");
            if (dim != 0 && dim != 1)
                fail("reduce", "'dim' must be 0 or 1", error_type::ArgError);
            int rtype = reduce_op_of(text_or(_fw, 2, "reduce", "rtype", "avg"), "reduce");
            int dtype = optional_depth(_fw, 3, "reduce", "dtype", -1);
            cv::Mat out;
            cv::reduce(*m, out, static_cast<int>(dim), rtype, dtype);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_find_peaks(fwrap& _fw) {
        guard("find_peaks", [&] {
            cv::Mat* m = image(_fw, 0, "find_peaks", "heatmap");
            require_1ch(*m, "find_peaks", "heatmap");
            double thresh = number(_fw, 1, "find_peaks", "thresh");
            if (!std::isfinite(thresh))
                fail("find_peaks", "'thresh' must be finite", error_type::ArgError);
            double min_dist = number_or(_fw, 2, "find_peaks", "min_dist", 1.0);
            if (!std::isfinite(min_dist) || min_dist < 1.0)
                fail("find_peaks", "'min_dist' must be finite and >= 1", error_type::ArgError);
            std::int64_t max_count = integer_or(_fw, 3, "find_peaks", "max_count", 0);
            if (max_count < 0)
                fail("find_peaks", "'max_count' must be >= 0", error_type::ArgError);
            const char* mode_s = text_or(_fw, 4, "find_peaks", "mode", "max");
            bool find_max = true;
            if (std::strcmp(mode_s, "max") == 0) find_max = true;
            else if (std::strcmp(mode_s, "min") == 0) find_max = false;
            else fail("find_peaks", "mode must be 'max' or 'min'", error_type::ArgError);

            cv::Mat f64;
            if (m->depth() == CV_64F) f64 = *m;
            else m->convertTo(f64, CV_64F);

            cv::Mat ext;
            cv::Mat k = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3));
            if (find_max) cv::dilate(f64, ext, k, cv::Point(-1, -1), 1, cv::BORDER_REPLICATE);
            else cv::erode(f64, ext, k, cv::Point(-1, -1), 1, cv::BORDER_REPLICATE);

            struct Peak {
                int x;
                int y;
                double score;
            };
            std::vector<Peak> cands;
            for (int y = 0; y < f64.rows; y++) {
                const double* row = f64.ptr<double>(y);
                const double* erow = ext.ptr<double>(y);
                for (int x = 0; x < f64.cols; x++) {
                    double v = row[x];
                    if (v != erow[x]) continue;
                    if (find_max ? (v < thresh) : (v > thresh)) continue;
                    cands.push_back({x, y, v});
                }
            }

            std::sort(cands.begin(), cands.end(), [find_max](const Peak& a, const Peak& b) {
                if (a.score != b.score) return find_max ? (a.score > b.score) : (a.score < b.score);
                if (a.y != b.y) return a.y < b.y;
                return a.x < b.x;
            });

            double min_dist2 = min_dist * min_dist;
            std::vector<Peak> kept;
            for (const Peak& p : cands) {
                bool suppressed = false;
                for (const Peak& q : kept) {
                    double dx = static_cast<double>(p.x - q.x);
                    double dy = static_cast<double>(p.y - q.y);
                    if (dx * dx + dy * dy < min_dist2) {
                        suppressed = true;
                        break;
                    }
                }
                if (suppressed) continue;
                kept.push_back(p);
                if (max_count > 0 && static_cast<std::int64_t>(kept.size()) >= max_count) break;
            }

            alx::varvec out;
            out.reserve(kept.size());
            for (const Peak& p : kept) {
                alx::varmap item;
                item["x"] = alx::variant(static_cast<alx::int_64>(p.x));
                item["y"] = alx::variant(static_cast<alx::int_64>(p.y));
                item["score"] = alx::variant(p.score);
                out.push_back(alx::variant(std::move(item)));
            }
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_sum(fwrap& _fw) {
        guard("sum", [&] {
            cv::Mat* m = image(_fw, 0, "sum", "img");
            if (m->channels() > 4) fail("sum", "'img' must have 1 to 4 channels", error_type::ArgError);
            cv::Scalar s = cv::sum(*m);
            alx::varvec out;
            out.reserve(static_cast<size_t>(m->channels()));
            for (int c = 0; c < m->channels(); c++) out.push_back(alx::variant(s[c]));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_integral(fwrap& _fw) {
        guard("integral", [&] {
            cv::Mat* m = image(_fw, 0, "integral", "img");
            int sdepth = optional_depth(_fw, 1, "integral", "dtype", CV_64F);
            if (sdepth != CV_32S && sdepth != CV_32F && sdepth != CV_64F)
                fail("integral", "'dtype' must be 32s, 32f, or 64f", error_type::ArgError);
            cv::Mat out;
            cv::integral(*m, out, sdepth);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_kmeans(fwrap& _fw) {
        guard("kmeans", [&] {
            const alx::variant& dv = req(_fw, 0, "kmeans", "data");
            cv::Mat samples;
            if (dv.is<alx::anyptr>()) {
                cv::Mat* m = image(_fw, 0, "kmeans", "data");
                cv::Mat f;
                if (m->depth() == CV_32F) f = *m;
                else m->convertTo(f, CV_32F);
                samples = f.reshape(1, m->rows * m->cols);
                if (!samples.isContinuous()) samples = samples.clone();
            } else if (dv.is<alx::varvec>()) {
                const alx::varvec& rows = dv.to<alx::varvec>();
                if (rows.empty()) fail("kmeans", "'data' must not be empty", error_type::ArgError);
                if (!rows[0].is<alx::varvec>())
                    fail("kmeans", "'data' expected 2D vec of numbers", error_type::TypeError);
                size_t dims = rows[0].to<alx::varvec>().size();
                if (dims == 0) fail("kmeans", "'data' feature dimension must be > 0", error_type::ArgError);
                samples.create(static_cast<int>(rows.size()), static_cast<int>(dims), CV_32F);
                for (size_t r = 0; r < rows.size(); r++) {
                    if (!rows[r].is<alx::varvec>())
                        fail("kmeans", "'data' row expected vec of numbers", error_type::TypeError);
                    const alx::varvec& row = rows[r].to<alx::varvec>();
                    if (row.size() != dims)
                        fail("kmeans", "'data' rows must have identical length", error_type::ArgError);
                    float* dst = samples.ptr<float>(static_cast<int>(r));
                    for (size_t c = 0; c < dims; c++) dst[c] = static_cast<float>(num_val(row[c], "kmeans", "data"));
                }
            } else {
                fail("kmeans", "'data' expected image handle or 2D vec", error_type::TypeError);
            }

            int k = positive_int(_fw, 1, "kmeans", "k");
            if (k > samples.rows) fail("kmeans", "'k' must not exceed sample count", error_type::ArgError);
            int attempts = positive_int_or(_fw, 2, "kmeans", "attempts", 3);
            int max_iter = positive_int_or(_fw, 3, "kmeans", "max_iter", 100);
            double eps = number_or(_fw, 4, "kmeans", "eps", 0.1);
            if (!std::isfinite(eps) || eps < 0.0) fail("kmeans", "'eps' must be >= 0", error_type::ArgError);

            cv::Mat labels, centers;
            cv::TermCriteria crit(cv::TermCriteria::EPS | cv::TermCriteria::MAX_ITER, max_iter, eps);
            double compact = cv::kmeans(samples, k, labels, crit, attempts, cv::KMEANS_PP_CENTERS, centers);

            alx::varvec vlabels;
            vlabels.reserve(static_cast<size_t>(labels.rows));
            for (int i = 0; i < labels.rows; i++)
                vlabels.push_back(alx::variant(static_cast<alx::int_64>(labels.at<int>(i, 0))));

            alx::varvec vcenters;
            vcenters.reserve(static_cast<size_t>(centers.rows));
            for (int r = 0; r < centers.rows; r++) {
                alx::varvec crow;
                crow.reserve(static_cast<size_t>(centers.cols));
                const float* cp = centers.ptr<float>(r);
                for (int c = 0; c < centers.cols; c++) crow.push_back(alx::variant(static_cast<double>(cp[c])));
                vcenters.push_back(alx::variant(std::move(crow)));
            }

            alx::varmap out;
            out["compactness"] = alx::variant(compact);
            out["labels"] = alx::variant(std::move(vlabels));
            out["centers"] = alx::variant(std::move(vcenters));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

} // namespace

namespace axc_cv {

    void register_stat(fwrap& _fw) {
        _fw.bind("mean_std", fn_mean_std, "stat");
        _fw.bind("min_max_loc", fn_min_max_loc, "stat");
        _fw.bind("count_nonzero", fn_count_nonzero, "stat");
        _fw.bind("find_nonzero", fn_find_nonzero, "stat");
        _fw.bind("hist", fn_hist, "stat");
        _fw.bind("compare_hist", fn_compare_hist, "stat");
        _fw.bind("reduce", fn_reduce, "stat");
        _fw.bind("find_peaks", fn_find_peaks, "stat");
        _fw.bind("sum", fn_sum, "stat");
        _fw.bind("integral", fn_integral, "stat");
        _fw.bind("kmeans", fn_kmeans, "stat");
    }

} // namespace axc_cv
