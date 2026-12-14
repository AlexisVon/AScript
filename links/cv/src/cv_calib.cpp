#include "cv_util.h"

#include <opencv2/calib3d.hpp>
#include <opencv2/imgproc.hpp>

#include <cmath>
#include <cstring>
#include <vector>

namespace {

    using namespace axc_cv;

    cv::Mat parse_mat3x3(const alx::variant& _v, const char* _fn, const char* _name) {
        if (!_v.is<alx::varvec>())
            fail(_fn, std::string("'") + _name + "' expected 3x3 or 9-element vec", error_type::TypeError);
        const alx::varvec& arr = _v.to<alx::varvec>();
        cv::Mat M(3, 3, CV_64FC1);
        if (arr.size() == 9) {
            for (int r = 0; r < 3; r++)
                for (int c = 0; c < 3; c++)
                    M.at<double>(r, c) = num_val(arr[static_cast<size_t>(r * 3 + c)], _fn, _name);
        } else if (arr.size() == 3) {
            for (int r = 0; r < 3; r++) {
                if (!arr[static_cast<size_t>(r)].is<alx::varvec>())
                    fail(_fn, std::string("'") + _name + "' expected 3x3 numeric vec", error_type::TypeError);
                const alx::varvec& row = arr[static_cast<size_t>(r)].to<alx::varvec>();
                if (row.size() != 3)
                    fail(_fn, std::string("'") + _name + "' rows must have 3 elements", error_type::ArgError);
                for (int c = 0; c < 3; c++) M.at<double>(r, c) = num_val(row[static_cast<size_t>(c)], _fn, _name);
            }
        } else {
            fail(_fn, std::string("'") + _name + "' expected 3x3 or 9-element vec", error_type::ArgError);
        }
        return M;
    }

    cv::Mat parse_dist_coeffs(fwrap& _fw, size_t _i, const char* _fn, const char* _name) {
        if (_i >= _fw.size() || _fw[_i].null()) return cv::Mat::zeros(1, 5, CV_64FC1);
        const alx::variant& v = _fw[_i];
        if (!v.is<alx::varvec>()) fail(_fn, std::string("'") + _name + "' expected numeric vec", error_type::TypeError);
        const alx::varvec& arr = v.to<alx::varvec>();
        if (arr.empty()) return cv::Mat();
        size_t n = arr.size();
        if (n != 4 && n != 5 && n != 8 && n != 12 && n != 14)
            fail(_fn, std::string("'") + _name + "' length must be 0, 4, 5, 8, 12, or 14", error_type::ArgError);
        cv::Mat d(1, static_cast<int>(n), CV_64FC1);
        for (size_t k = 0; k < n; k++) d.at<double>(0, static_cast<int>(k)) = num_val(arr[k], _fn, _name);
        return d;
    }

    cv::Mat parse_vec3d(const alx::variant& _v, const char* _fn, const char* _name) {
        if (!_v.is<alx::varvec>()) fail(_fn, std::string("'") + _name + "' expected [x, y, z]", error_type::TypeError);
        const alx::varvec& arr = _v.to<alx::varvec>();
        if (arr.size() != 3) fail(_fn, std::string("'") + _name + "' must have 3 elements", error_type::ArgError);
        cv::Mat m(3, 1, CV_64FC1);
        for (int i = 0; i < 3; i++) m.at<double>(i, 0) = num_val(arr[static_cast<size_t>(i)], _fn, _name);
        return m;
    }

    std::vector<cv::Point3f> parse_points_3f(const alx::variant& _v, const char* _fn, const char* _name,
                                             size_t _min_pts) {
        if (!_v.is<alx::varvec>())
            fail(_fn, std::string("'") + _name + "' expected vec of [x, y, z]", error_type::TypeError);
        const alx::varvec& arr = _v.to<alx::varvec>();
        if (arr.size() < _min_pts)
            fail(_fn, std::string("'") + _name + "' needs at least " + std::to_string(_min_pts) + " points",
                 error_type::ArgError);
        std::vector<cv::Point3f> out;
        out.reserve(arr.size());
        for (const alx::variant& elem : arr) {
            if (!elem.is<alx::varvec>())
                fail(_fn, std::string("'") + _name + "' element expected [x, y, z]", error_type::TypeError);
            const alx::varvec& pt = elem.to<alx::varvec>();
            if (pt.size() != 3)
                fail(_fn, std::string("'") + _name + "' point must have 3 coordinates", error_type::ArgError);
            float fx = static_cast<float>(num_val(pt[0], _fn, _name));
            float fy = static_cast<float>(num_val(pt[1], _fn, _name));
            float fz = static_cast<float>(num_val(pt[2], _fn, _name));
            if (!std::isfinite(fx) || !std::isfinite(fy) || !std::isfinite(fz))
                fail(_fn, std::string("'") + _name + "' coordinate out of float range", error_type::ArgError);
            out.emplace_back(fx, fy, fz);
        }
        return out;
    }

    alx::varvec pack_mat3x3(const cv::Mat& _m) {
        cv::Mat d;
        _m.convertTo(d, CV_64F);
        alx::varvec rows;
        rows.reserve(3);
        for (int r = 0; r < 3; r++) {
            alx::varvec row;
            row.reserve(3);
            for (int c = 0; c < 3; c++) row.push_back(alx::variant(d.at<double>(r, c)));
            rows.push_back(alx::variant(std::move(row)));
        }
        return rows;
    }

    alx::varvec pack_vec_doubles(const cv::Mat& _m) {
        cv::Mat d;
        _m.convertTo(d, CV_64F);
        cv::Mat flat = d.reshape(1, 1);
        alx::varvec out;
        out.reserve(static_cast<size_t>(flat.cols));
        for (int i = 0; i < flat.cols; i++) out.push_back(alx::variant(flat.at<double>(0, i)));
        return out;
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

    void fn_find_chessboard(fwrap& _fw) {
        guard("find_chessboard", [&] {
            cv::Mat* m = image(_fw, 0, "find_chessboard", "img");
            if (m->depth() != CV_8U || (m->channels() != 1 && m->channels() != 3))
                fail("find_chessboard", "'img' must be 8u 1- or 3-channel", error_type::ArgError);
            int cols = positive_int(_fw, 1, "find_chessboard", "cols");
            int rows = positive_int(_fw, 2, "find_chessboard", "rows");
            bool use_sb = boolean_or(_fw, 3, "find_chessboard", "sb", true);
            cv::Mat gray;
            if (m->channels() == 3)
                cv::cvtColor(*m, gray, cv::COLOR_BGR2GRAY);
            else
                gray = *m;

            std::vector<cv::Point2f> corners;
            bool found = false;
            if (use_sb) {
                found = cv::findChessboardCornersSB(gray, cv::Size(cols, rows), corners);
            } else {
                found = cv::findChessboardCorners(gray, cv::Size(cols, rows), corners);
                if (found) {
                    cv::cornerSubPix(gray, corners, cv::Size(11, 11), cv::Size(-1, -1),
                                     cv::TermCriteria(cv::TermCriteria::EPS | cv::TermCriteria::MAX_ITER, 30, 0.001));
                }
            }
            alx::varmap out;
            out["found"] = alx::variant(found);
            out["corners"] = alx::variant(pack_points_2f(corners));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_find_circles_grid(fwrap& _fw) {
        guard("find_circles_grid", [&] {
            cv::Mat* m = image(_fw, 0, "find_circles_grid", "img");
            if (m->depth() != CV_8U || (m->channels() != 1 && m->channels() != 3))
                fail("find_circles_grid", "'img' must be 8u 1- or 3-channel", error_type::ArgError);
            int cols = positive_int(_fw, 1, "find_circles_grid", "cols");
            int rows = positive_int(_fw, 2, "find_circles_grid", "rows");
            bool symmetric = boolean_or(_fw, 3, "find_circles_grid", "symmetric", true);
            int flags = symmetric ? cv::CALIB_CB_SYMMETRIC_GRID : cv::CALIB_CB_ASYMMETRIC_GRID;
            std::vector<cv::Point2f> centers;
            bool found = cv::findCirclesGrid(*m, cv::Size(cols, rows), centers, flags);
            alx::varmap out;
            out["found"] = alx::variant(found);
            out["centers"] = alx::variant(pack_points_2f(centers));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_calibrate(fwrap& _fw) {
        guard("calibrate", [&] {
            const alx::variant& ov = req(_fw, 0, "calibrate", "obj_pts");
            const alx::variant& iv = req(_fw, 1, "calibrate", "img_pts");
            int w = dimension(_fw, 2, "calibrate", "width");
            int h = dimension(_fw, 3, "calibrate", "height");
            if (!ov.is<alx::varvec>() || !iv.is<alx::varvec>())
                fail("calibrate", "'obj_pts' and 'img_pts' must be vecs of views", error_type::TypeError);
            const alx::varvec& oarr = ov.to<alx::varvec>();
            const alx::varvec& iarr = iv.to<alx::varvec>();
            if (oarr.empty() || oarr.size() != iarr.size())
                fail("calibrate", "'obj_pts' and 'img_pts' must be non-empty and equal length", error_type::ArgError);

            std::vector<std::vector<cv::Point3f>> obj_views;
            std::vector<std::vector<cv::Point2f>> img_views;
            obj_views.reserve(oarr.size());
            img_views.reserve(iarr.size());
            for (size_t k = 0; k < oarr.size(); k++) {
                auto op = parse_points_3f(oarr[k], "calibrate", "obj_pts", 4);
                auto ip = parse_points_2f(iarr[k], "calibrate", "img_pts", 4);
                if (op.size() != ip.size())
                    fail("calibrate", "object and image point counts must match in each view", error_type::ArgError);
                obj_views.push_back(std::move(op));
                img_views.push_back(std::move(ip));
            }

            cv::Mat K, dist;
            std::vector<cv::Mat> rvecs, tvecs;
            double rms = cv::calibrateCamera(obj_views, img_views, cv::Size(w, h), K, dist, rvecs, tvecs);

            alx::varvec rv_out, tv_out;
            rv_out.reserve(rvecs.size());
            tv_out.reserve(tvecs.size());
            for (size_t k = 0; k < rvecs.size(); k++) {
                rv_out.push_back(alx::variant(pack_vec_doubles(rvecs[k])));
                tv_out.push_back(alx::variant(pack_vec_doubles(tvecs[k])));
            }
            alx::varmap out;
            out["rms"] = alx::variant(rms);
            out["K"] = alx::variant(pack_mat3x3(K));
            out["dist"] = alx::variant(pack_vec_doubles(dist));
            out["rvecs"] = alx::variant(std::move(rv_out));
            out["tvecs"] = alx::variant(std::move(tv_out));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_undistort(fwrap& _fw) {
        guard("undistort", [&] {
            cv::Mat* m = image(_fw, 0, "undistort", "img");
            cv::Mat K = parse_mat3x3(req(_fw, 1, "undistort", "K"), "undistort", "K");
            cv::Mat dist = parse_dist_coeffs(_fw, 2, "undistort", "dist");
            double alpha = number_or(_fw, 3, "undistort", "alpha", -1.0);
            if (!std::isfinite(alpha) || alpha > 1.0)
                fail("undistort", "'alpha' must be in [0, 1] or negative", error_type::ArgError);
            cv::Mat new_K = K;
            if (alpha >= 0.0) new_K = cv::getOptimalNewCameraMatrix(K, dist, m->size(), alpha);
            cv::Mat out;
            cv::undistort(*m, out, K, dist, new_K);
            _fw.freturn(wrap(std::move(out)));
        });
    }

    void fn_init_undistort_map(fwrap& _fw) {
        guard("init_undistort_map", [&] {
            cv::Mat K = parse_mat3x3(req(_fw, 0, "init_undistort_map", "K"), "init_undistort_map", "K");
            cv::Mat dist = parse_dist_coeffs(_fw, 1, "init_undistort_map", "dist");
            int w = dimension(_fw, 2, "init_undistort_map", "width");
            int h = dimension(_fw, 3, "init_undistort_map", "height");
            double alpha = number_or(_fw, 4, "init_undistort_map", "alpha", -1.0);
            if (!std::isfinite(alpha) || alpha > 1.0)
                fail("init_undistort_map", "'alpha' must be in [0, 1] or negative", error_type::ArgError);
            cv::Mat new_K = K;
            if (alpha >= 0.0) new_K = cv::getOptimalNewCameraMatrix(K, dist, cv::Size(w, h), alpha);
            cv::Mat map_x, map_y;
            cv::initUndistortRectifyMap(K, dist, cv::Mat(), new_K, cv::Size(w, h), CV_32FC1, map_x, map_y);
            alx::varmap out;
            out["map_x"] = wrap(std::move(map_x));
            out["map_y"] = wrap(std::move(map_y));
            out["new_K"] = alx::variant(pack_mat3x3(new_K));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_undistort_points(fwrap& _fw) {
        guard("undistort_points", [&] {
            auto pts = parse_points_2f(req(_fw, 0, "undistort_points", "points"), "undistort_points", "points", 1);
            cv::Mat K = parse_mat3x3(req(_fw, 1, "undistort_points", "K"), "undistort_points", "K");
            cv::Mat dist = parse_dist_coeffs(_fw, 2, "undistort_points", "dist");
            cv::Mat new_K;
            if (_fw.size() > 3 && !_fw[3].null())
                new_K = parse_mat3x3(_fw[3], "undistort_points", "new_K");
            else
                new_K = K;
            std::vector<cv::Point2f> dst;
            cv::undistortPoints(pts, dst, K, dist, cv::noArray(), new_K);
            _fw.freturn(alx::variant(pack_points_2f(dst)));
        });
    }

    void fn_find_homography(fwrap& _fw) {
        guard("find_homography", [&] {
            auto src = parse_points_2f(req(_fw, 0, "find_homography", "src"), "find_homography", "src", 4);
            auto dst = parse_points_2f(req(_fw, 1, "find_homography", "dst"), "find_homography", "dst", 4);
            if (src.size() != dst.size())
                fail("find_homography", "'src' and 'dst' must have the same length", error_type::ArgError);
            const char* ms = text_or(_fw, 2, "find_homography", "method", "ransac");
            int method = cv::RANSAC;
            if (std::strcmp(ms, "ransac") == 0)
                method = cv::RANSAC;
            else if (std::strcmp(ms, "lmeds") == 0)
                method = cv::LMEDS;
            else if (std::strcmp(ms, "rho") == 0)
                method = cv::RHO;
            else if (std::strcmp(ms, "all") == 0)
                method = 0;
            else
                fail("find_homography", std::string("unknown method '") + ms + "'", error_type::ArgError);
            double thr = number_or(_fw, 3, "find_homography", "ransac_thresh", 3.0);
            if (!std::isfinite(thr) || thr <= 0.0)
                fail("find_homography", "'ransac_thresh' must be > 0", error_type::ArgError);

            cv::Mat mask;
            cv::Mat H = cv::findHomography(src, dst, method, thr, mask);
            alx::varmap out;
            if (H.empty()) {
                out["ok"] = alx::variant(false);
                out["H"] = alx::variant(alx::varvec());
                out["inliers"] = alx::variant(alx::varvec());
                out["inlier_count"] = alx::variant(static_cast<alx::int_64>(0));
            } else {
                out["ok"] = alx::variant(true);
                out["H"] = alx::variant(pack_vec_doubles(H));
                alx::varvec inl;
                alx::int_64 cnt = 0;
                inl.reserve(src.size());
                for (size_t i = 0; i < src.size(); i++) {
                    bool ok = mask.empty() || mask.at<unsigned char>(static_cast<int>(i), 0) != 0;
                    inl.push_back(alx::variant(ok));
                    if (ok) cnt++;
                }
                out["inliers"] = alx::variant(std::move(inl));
                out["inlier_count"] = alx::variant(cnt);
            }
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_estimate_affine(fwrap& _fw) {
        guard("estimate_affine", [&] {
            auto src = parse_points_2f(req(_fw, 0, "estimate_affine", "src"), "estimate_affine", "src", 3);
            auto dst = parse_points_2f(req(_fw, 1, "estimate_affine", "dst"), "estimate_affine", "dst", 3);
            if (src.size() != dst.size())
                fail("estimate_affine", "'src' and 'dst' must have the same length", error_type::ArgError);
            const char* mode = text_or(_fw, 2, "estimate_affine", "mode", "partial");
            bool partial = true;
            if (std::strcmp(mode, "partial") == 0)
                partial = true;
            else if (std::strcmp(mode, "full") == 0)
                partial = false;
            else
                fail("estimate_affine", std::string("unknown mode '") + mode + "'", error_type::ArgError);
            double thr = number_or(_fw, 3, "estimate_affine", "ransac_thresh", 3.0);
            if (!std::isfinite(thr) || thr <= 0.0)
                fail("estimate_affine", "'ransac_thresh' must be > 0", error_type::ArgError);

            cv::Mat mask;
            cv::Mat M = partial ? cv::estimateAffinePartial2D(src, dst, mask, cv::RANSAC, thr)
                                : cv::estimateAffine2D(src, dst, mask, cv::RANSAC, thr);
            alx::varmap out;
            if (M.empty()) {
                out["ok"] = alx::variant(false);
                out["matrix"] = alx::variant(alx::varvec());
                out["inliers"] = alx::variant(alx::varvec());
                out["inlier_count"] = alx::variant(static_cast<alx::int_64>(0));
            } else {
                out["ok"] = alx::variant(true);
                out["matrix"] = alx::variant(pack_vec_doubles(M));
                alx::varvec inl;
                alx::int_64 cnt = 0;
                inl.reserve(src.size());
                for (size_t i = 0; i < src.size(); i++) {
                    bool ok = mask.empty() || mask.at<unsigned char>(static_cast<int>(i), 0) != 0;
                    inl.push_back(alx::variant(ok));
                    if (ok) cnt++;
                }
                out["inliers"] = alx::variant(std::move(inl));
                out["inlier_count"] = alx::variant(cnt);
            }
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_solve_pnp(fwrap& _fw) {
        guard("solve_pnp", [&] {
            auto obj = parse_points_3f(req(_fw, 0, "solve_pnp", "obj_pts"), "solve_pnp", "obj_pts", 4);
            auto img = parse_points_2f(req(_fw, 1, "solve_pnp", "img_pts"), "solve_pnp", "img_pts", 4);
            if (obj.size() != img.size())
                fail("solve_pnp", "'obj_pts' and 'img_pts' must have the same length", error_type::ArgError);
            cv::Mat K = parse_mat3x3(req(_fw, 2, "solve_pnp", "K"), "solve_pnp", "K");
            cv::Mat dist = parse_dist_coeffs(_fw, 3, "solve_pnp", "dist");
            bool ransac = boolean_or(_fw, 4, "solve_pnp", "ransac", false);
            const char* fs = text_or(_fw, 5, "solve_pnp", "method", "iterative");
            int flag = cv::SOLVEPNP_ITERATIVE;
            if (std::strcmp(fs, "iterative") == 0)
                flag = cv::SOLVEPNP_ITERATIVE;
            else if (std::strcmp(fs, "epnp") == 0)
                flag = cv::SOLVEPNP_EPNP;
            else if (std::strcmp(fs, "ippe") == 0)
                flag = cv::SOLVEPNP_IPPE;
            else if (std::strcmp(fs, "ippe_square") == 0)
                flag = cv::SOLVEPNP_IPPE_SQUARE;
            else if (std::strcmp(fs, "sqpnp") == 0)
                flag = cv::SOLVEPNP_SQPNP;
            else
                fail("solve_pnp", std::string("unknown method '") + fs + "'", error_type::ArgError);

            cv::Mat rvec, tvec;
            cv::Mat inliers;
            bool ok = false;
            if (ransac) {
                ok = cv::solvePnPRansac(obj, img, K, dist, rvec, tvec, false, 100, 8.0f, 0.99, inliers, flag);
            } else {
                ok = cv::solvePnP(obj, img, K, dist, rvec, tvec, false, flag);
            }
            alx::varmap out;
            out["ok"] = alx::variant(ok);
            out["rvec"] = alx::variant(ok ? pack_vec_doubles(rvec) : alx::varvec());
            out["tvec"] = alx::variant(ok ? pack_vec_doubles(tvec) : alx::varvec());
            alx::varvec inl;
            if (ok && ransac && !inliers.empty()) {
                inl.reserve(static_cast<size_t>(inliers.rows));
                for (int i = 0; i < inliers.rows; i++)
                    inl.push_back(alx::variant(static_cast<alx::int_64>(inliers.at<int>(i, 0))));
            }
            out["inliers"] = alx::variant(std::move(inl));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_project_points(fwrap& _fw) {
        guard("project_points", [&] {
            auto obj = parse_points_3f(req(_fw, 0, "project_points", "obj_pts"), "project_points", "obj_pts", 1);
            cv::Mat rvec = parse_vec3d(req(_fw, 1, "project_points", "rvec"), "project_points", "rvec");
            cv::Mat tvec = parse_vec3d(req(_fw, 2, "project_points", "tvec"), "project_points", "tvec");
            cv::Mat K = parse_mat3x3(req(_fw, 3, "project_points", "K"), "project_points", "K");
            cv::Mat dist = parse_dist_coeffs(_fw, 4, "project_points", "dist");
            std::vector<cv::Point2f> dst;
            cv::projectPoints(obj, rvec, tvec, K, dist, dst);
            _fw.freturn(alx::variant(pack_points_2f(dst)));
        });
    }

    void fn_rodrigues(fwrap& _fw) {
        guard("rodrigues", [&] {
            const alx::variant& v = req(_fw, 0, "rodrigues", "src");
            if (!v.is<alx::varvec>())
                fail("rodrigues", "'src' expected 3-element vec or 3x3 matrix", error_type::TypeError);
            const alx::varvec& arr = v.to<alx::varvec>();
            cv::Mat dst;
            if (arr.size() == 3 && !arr[0].is<alx::varvec>()) {
                cv::Mat rvec = parse_vec3d(v, "rodrigues", "src");
                cv::Rodrigues(rvec, dst);
                _fw.freturn(alx::variant(pack_mat3x3(dst)));
            } else {
                cv::Mat R = parse_mat3x3(v, "rodrigues", "src");
                cv::Rodrigues(R, dst);
                _fw.freturn(alx::variant(pack_vec_doubles(dst)));
            }
        });
    }

} // namespace

namespace axc_cv {

    void register_calib(fwrap& _fw) {
        _fw.bind("find_chessboard", fn_find_chessboard, "calib");
        _fw.bind("find_circles_grid", fn_find_circles_grid, "calib");
        _fw.bind("calibrate", fn_calibrate, "calib");
        _fw.bind("undistort", fn_undistort, "calib");
        _fw.bind("init_undistort_map", fn_init_undistort_map, "calib");
        _fw.bind("undistort_points", fn_undistort_points, "calib");
        _fw.bind("find_homography", fn_find_homography, "calib");
        _fw.bind("estimate_affine", fn_estimate_affine, "calib");
        _fw.bind("solve_pnp", fn_solve_pnp, "calib");
        _fw.bind("project_points", fn_project_points, "calib");
        _fw.bind("rodrigues", fn_rodrigues, "calib");
    }

} // namespace axc_cv
