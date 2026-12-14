#include "cv_util.h"

#include <opencv2/features2d.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

    using namespace axc_cv;

    void require_8u_or_32f_c1(const cv::Mat& _m, const char* _fn, const char* _name) {
        if (_m.channels() != 1 || (_m.depth() != CV_8U && _m.depth() != CV_32F))
            fail(_fn, std::string("'") + _name + "' must be 8u or 32f single-channel", error_type::ArgError);
    }

    cv::Size parse_size_pair(fwrap& _fw, size_t _i, const char* _fn, const char* _name, int _def, int _min_val) {
        if (_i >= _fw.size() || _fw[_i].null()) return cv::Size(_def, _def);
        const alx::variant& v = _fw[_i];
        auto check = [&](std::int64_t _val) -> int {
            if (_val < _min_val || _val > INT_MAX)
                fail(_fn, std::string("'") + _name + "' out of range", error_type::ArgError);
            return static_cast<int>(_val);
        };
        if (v.is<alx::int_64>()) {
            int s = check(v.to<alx::int_64>());
            return cv::Size(s, s);
        }
        if (v.is<alx::varvec>()) {
            const alx::varvec& arr = v.to<alx::varvec>();
            if (arr.size() != 2 || !arr[0].is<alx::int_64>() || !arr[1].is<alx::int_64>())
                fail(_fn, std::string("'") + _name + "' expected int or [w, h]", error_type::ArgError);
            return cv::Size(check(arr[0].to<alx::int_64>()), check(arr[1].to<alx::int_64>()));
        }
        fail(_fn, std::string("'") + _name + "' expected int or [w, h]", error_type::TypeError);
    }

    alx::varvec pack_points_2f(const std::vector<cv::Point2f>& _pts) {
        alx::varvec out;
        out.reserve(_pts.size());
        for (const cv::Point2f& p : _pts) {
            alx::varvec pt;
            pt.reserve(2);
            pt.push_back(alx::variant(static_cast<double>(p.x)));
            pt.push_back(alx::variant(static_cast<double>(p.y)));
            out.push_back(alx::variant(std::move(pt)));
        }
        return out;
    }

    void fn_good_features(fwrap& _fw) {
        guard("good_features", [&] {
            cv::Mat* m = image(_fw, 0, "good_features", "img");
            require_8u_or_32f_c1(*m, "good_features", "img");
            std::int64_t max_c = integer_or(_fw, 1, "good_features", "max_corners", 100);
            if (max_c < 0 || max_c > INT_MAX)
                fail("good_features", "'max_corners' must be >= 0", error_type::ArgError);
            double quality = number_or(_fw, 2, "good_features", "quality", 0.01);
            if (!std::isfinite(quality) || quality <= 0.0)
                fail("good_features", "'quality' must be > 0", error_type::ArgError);
            double min_dist = number_or(_fw, 3, "good_features", "min_dist", 10.0);
            if (!std::isfinite(min_dist) || min_dist < 0.0)
                fail("good_features", "'min_dist' must be >= 0", error_type::ArgError);
            cv::Mat mask = optional_mask(_fw, 4, "good_features", m->size());
            int block_size = positive_int_or(_fw, 5, "good_features", "block_size", 3);
            bool use_harris = boolean_or(_fw, 6, "good_features", "use_harris", false);
            double k = number_or(_fw, 7, "good_features", "k", 0.04);
            if (!std::isfinite(k)) fail("good_features", "'k' must be finite", error_type::ArgError);

            std::vector<cv::Point2f> corners;
            cv::goodFeaturesToTrack(*m, corners, static_cast<int>(max_c), quality, min_dist, mask, block_size,
                                    use_harris, k);
            _fw.freturn(alx::variant(pack_points_2f(corners)));
        });
    }

    void fn_corner_subpix(fwrap& _fw) {
        guard("corner_subpix", [&] {
            cv::Mat* m = image(_fw, 0, "corner_subpix", "img");
            require_8u_or_32f_c1(*m, "corner_subpix", "img");
            std::vector<cv::Point2f> corners =
                parse_points_2f(req(_fw, 1, "corner_subpix", "points"), "corner_subpix", "points", 1);
            cv::Size win = parse_size_pair(_fw, 2, "corner_subpix", "win_size", 5, 1);
            cv::Size zero = parse_size_pair(_fw, 3, "corner_subpix", "zero_zone", -1, -1);
            int max_iter = positive_int_or(_fw, 4, "corner_subpix", "max_iter", 30);
            double eps = number_or(_fw, 5, "corner_subpix", "eps", 0.01);
            if (!std::isfinite(eps) || eps <= 0.0)
                fail("corner_subpix", "'eps' must be > 0", error_type::ArgError);

            cv::TermCriteria criteria(cv::TermCriteria::EPS | cv::TermCriteria::MAX_ITER, max_iter, eps);
            cv::cornerSubPix(*m, corners, win, zero, criteria);
            _fw.freturn(alx::variant(pack_points_2f(corners)));
        });
    }

    void fn_phase_correlate(fwrap& _fw) {
        guard("phase_correlate", [&] {
            cv::Mat* a = image(_fw, 0, "phase_correlate", "img1");
            cv::Mat* b = image(_fw, 1, "phase_correlate", "img2");
            if (a->channels() != 1 || b->channels() != 1)
                fail("phase_correlate", "inputs must be single-channel", error_type::ArgError);
            if (a->size() != b->size())
                fail("phase_correlate", "input images must have the same size", error_type::ArgError);
            bool use_hann = boolean_or(_fw, 2, "phase_correlate", "use_hann", true);

            int target_depth = (a->depth() == CV_64F && b->depth() == CV_64F) ? CV_64F : CV_32F;
            cv::Mat fa, fb;
            if (a->depth() == target_depth)
                fa = *a;
            else
                a->convertTo(fa, target_depth);
            if (b->depth() == target_depth)
                fb = *b;
            else
                b->convertTo(fb, target_depth);

            cv::Mat window;
            if (use_hann) cv::createHanningWindow(window, fa.size(), target_depth);
            double response = 0.0;
            cv::Point2d shift = cv::phaseCorrelate(fa, fb, window, &response);

            alx::varmap out;
            out["dx"] = alx::variant(shift.x);
            out["dy"] = alx::variant(shift.y);
            out["response"] = alx::variant(response);
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    alx::varmap pack_features(const std::vector<cv::KeyPoint>& _kps, cv::Mat&& _desc) {
        alx::varvec kp_vec;
        kp_vec.reserve(_kps.size());
        for (const cv::KeyPoint& kp : _kps) {
            alx::varmap item;
            item["x"] = alx::variant(static_cast<double>(kp.pt.x));
            item["y"] = alx::variant(static_cast<double>(kp.pt.y));
            item["size"] = alx::variant(static_cast<double>(kp.size));
            item["angle"] = alx::variant(static_cast<double>(kp.angle));
            item["response"] = alx::variant(static_cast<double>(kp.response));
            item["octave"] = alx::variant(static_cast<alx::int_64>(kp.octave));
            kp_vec.push_back(alx::variant(std::move(item)));
        }
        alx::varmap out;
        out["keypoints"] = alx::variant(std::move(kp_vec));
        out["descriptors"] = _desc.empty() ? alx::variant() : wrap(std::move(_desc));
        return out;
    }

    void fn_orb(fwrap& _fw) {
        guard("orb", [&] {
            cv::Mat* m = image(_fw, 0, "orb", "img");
            if (m->depth() != CV_8U) fail("orb", "'img' must have 8u depth", error_type::ArgError);
            int max_f = positive_int_or(_fw, 1, "orb", "max_features", 500);
            double scale = number_or(_fw, 2, "orb", "scale_factor", 1.2);
            int nlevels = positive_int_or(_fw, 3, "orb", "nlevels", 8);
            if (!std::isfinite(scale) || scale <= 1.0)
                fail("orb", "'scale_factor' must be > 1.0", error_type::ArgError);
            cv::Mat mask = optional_mask(_fw, 4, "orb", m->size());

            cv::Ptr<cv::ORB> det = cv::ORB::create(max_f, static_cast<float>(scale), nlevels);
            std::vector<cv::KeyPoint> kps;
            cv::Mat desc;
            det->detectAndCompute(*m, mask, kps, desc);
            _fw.freturn(alx::variant(pack_features(kps, std::move(desc))));
        });
    }

    void fn_akaze(fwrap& _fw) {
        guard("akaze", [&] {
            cv::Mat* m = image(_fw, 0, "akaze", "img");
            if (m->depth() != CV_8U) fail("akaze", "'img' must have 8u depth", error_type::ArgError);
            double thr = number_or(_fw, 1, "akaze", "threshold", 0.001);
            int octaves = positive_int_or(_fw, 2, "akaze", "octaves", 4);
            if (!std::isfinite(thr) || thr <= 0.0) fail("akaze", "'threshold' must be > 0", error_type::ArgError);
            cv::Mat mask = optional_mask(_fw, 3, "akaze", m->size());

            cv::Ptr<cv::AKAZE> det =
                cv::AKAZE::create(cv::AKAZE::DESCRIPTOR_MLDB, 0, 3, static_cast<float>(thr), octaves);
            std::vector<cv::KeyPoint> kps;
            cv::Mat desc;
            det->detectAndCompute(*m, mask, kps, desc);
            _fw.freturn(alx::variant(pack_features(kps, std::move(desc))));
        });
    }

    void fn_sift(fwrap& _fw) {
        guard("sift", [&] {
            cv::Mat* m = image(_fw, 0, "sift", "img");
            if (m->depth() != CV_8U) fail("sift", "'img' must have 8u depth", error_type::ArgError);
            std::int64_t max_f = integer_or(_fw, 1, "sift", "max_features", 0);
            if (max_f < 0 || max_f > INT_MAX) fail("sift", "'max_features' must be >= 0", error_type::ArgError);
            double contrast = number_or(_fw, 2, "sift", "contrast_thr", 0.04);
            double edge = number_or(_fw, 3, "sift", "edge_thr", 10.0);
            double sigma = number_or(_fw, 4, "sift", "sigma", 1.6);
            if (!std::isfinite(contrast) || contrast <= 0.0 || !std::isfinite(edge) || edge <= 0.0 ||
                !std::isfinite(sigma) || sigma <= 0.0)
                fail("sift", "thresholds and sigma must be > 0", error_type::ArgError);
            cv::Mat mask = optional_mask(_fw, 5, "sift", m->size());

            cv::Ptr<cv::SIFT> det = cv::SIFT::create(static_cast<int>(max_f), 3, contrast, edge, sigma);
            std::vector<cv::KeyPoint> kps;
            cv::Mat desc;
            det->detectAndCompute(*m, mask, kps, desc);
            _fw.freturn(alx::variant(pack_features(kps, std::move(desc))));
        });
    }

    void fn_match(fwrap& _fw) {
        guard("match", [&] {
            cv::Mat* d1 = image(_fw, 0, "match", "desc1");
            cv::Mat* d2 = image(_fw, 1, "match", "desc2");
            if (d1->type() != d2->type() || d1->cols != d2->cols)
                fail("match", "descriptor matrices must have the same type and column count", error_type::ArgError);
            double ratio = number_or(_fw, 2, "match", "ratio", 0.75);
            bool cross_check = boolean_or(_fw, 3, "match", "cross_check", false);
            if (!std::isfinite(ratio) || ratio <= 0.0 || ratio > 1.0)
                fail("match", "'ratio' must be in (0, 1]", error_type::ArgError);

            int norm_type = (d1->depth() == CV_8U) ? cv::NORM_HAMMING : cv::NORM_L2;
            std::vector<cv::DMatch> good;
            if (cross_check) {
                cv::BFMatcher matcher(norm_type, true);
                matcher.match(*d1, *d2, good);
            } else {
                cv::BFMatcher matcher(norm_type, false);
                if (d2->rows < 2) {
                    matcher.match(*d1, *d2, good);
                } else {
                    std::vector<std::vector<cv::DMatch>> knn;
                    matcher.knnMatch(*d1, *d2, knn, 2);
                    for (const auto& pair : knn) {
                        if (pair.size() >= 2 && pair[0].distance < ratio * pair[1].distance) good.push_back(pair[0]);
                    }
                }
            }
            std::sort(good.begin(), good.end(),
                      [](const cv::DMatch& _a, const cv::DMatch& _b) { return _a.distance < _b.distance; });

            alx::varvec out;
            out.reserve(good.size());
            for (const cv::DMatch& dm : good) {
                alx::varmap item;
                item["query_idx"] = alx::variant(static_cast<alx::int_64>(dm.queryIdx));
                item["train_idx"] = alx::variant(static_cast<alx::int_64>(dm.trainIdx));
                item["distance"] = alx::variant(static_cast<double>(dm.distance));
                out.push_back(alx::variant(std::move(item)));
            }
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

} // namespace

namespace axc_cv {

    void register_feat(fwrap& _fw) {
        _fw.bind("good_features", fn_good_features, "feat");
        _fw.bind("corner_subpix", fn_corner_subpix, "feat");
        _fw.bind("phase_correlate", fn_phase_correlate, "feat");
        _fw.bind("orb", fn_orb, "feat");
        _fw.bind("akaze", fn_akaze, "feat");
        _fw.bind("sift", fn_sift, "feat");
        _fw.bind("match", fn_match, "feat");
    }

} // namespace axc_cv
