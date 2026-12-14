#include "cv_util.h"

#include <opencv2/imgproc.hpp>

#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace {

    using namespace axc_cv;

    int contour_mode_of(const char* _s, const char* _fn) {
        if (std::strcmp(_s, "external") == 0) return cv::RETR_EXTERNAL;
        if (std::strcmp(_s, "list") == 0) return cv::RETR_LIST;
        if (std::strcmp(_s, "ccomp") == 0) return cv::RETR_CCOMP;
        if (std::strcmp(_s, "tree") == 0) return cv::RETR_TREE;
        fail(_fn, std::string("unknown contour mode '") + _s + "'", error_type::ArgError);
    }

    int contour_method_of(const char* _s, const char* _fn) {
        if (std::strcmp(_s, "simple") == 0) return cv::CHAIN_APPROX_SIMPLE;
        if (std::strcmp(_s, "none") == 0) return cv::CHAIN_APPROX_NONE;
        if (std::strcmp(_s, "tc89_l1") == 0) return cv::CHAIN_APPROX_TC89_L1;
        if (std::strcmp(_s, "tc89_kcos") == 0) return cv::CHAIN_APPROX_TC89_KCOS;
        fail(_fn, std::string("unknown contour method '") + _s + "'", error_type::ArgError);
    }

    int dist_type_of(const char* _s, const char* _fn) {
        if (std::strcmp(_s, "l2") == 0) return cv::DIST_L2;
        if (std::strcmp(_s, "l1") == 0) return cv::DIST_L1;
        if (std::strcmp(_s, "l12") == 0) return cv::DIST_L12;
        if (std::strcmp(_s, "fair") == 0) return cv::DIST_FAIR;
        if (std::strcmp(_s, "welsch") == 0) return cv::DIST_WELSCH;
        if (std::strcmp(_s, "huber") == 0) return cv::DIST_HUBER;
        fail(_fn, std::string("unknown distance type '") + _s + "'", error_type::ArgError);
    }

    int match_method_of(const char* _s, const char* _fn) {
        if (std::strcmp(_s, "sqdiff") == 0) return cv::TM_SQDIFF;
        if (std::strcmp(_s, "sqdiff_normed") == 0) return cv::TM_SQDIFF_NORMED;
        if (std::strcmp(_s, "ccorr") == 0) return cv::TM_CCORR;
        if (std::strcmp(_s, "ccorr_normed") == 0) return cv::TM_CCORR_NORMED;
        if (std::strcmp(_s, "ccoeff") == 0) return cv::TM_CCOEFF;
        if (std::strcmp(_s, "ccoeff_normed") == 0) return cv::TM_CCOEFF_NORMED;
        fail(_fn, std::string("unknown match method '") + _s + "'", error_type::ArgError);
    }

    void fn_blobs(fwrap& _fw) {
        guard("blobs", [&] {
            cv::Mat* m = image(_fw, 0, "blobs", "img");
            require_8uc1(*m, "blobs", "img");
            std::int64_t conn = integer_or(_fw, 1, "blobs", "connectivity", 8);
            if (conn != 4 && conn != 8)
                fail("blobs", "'connectivity' must be 4 or 8", error_type::ArgError);
            bool with_labels = boolean_or(_fw, 2, "blobs", "with_labels", false);
            std::int64_t min_area = integer_or(_fw, 3, "blobs", "min_area", 0);
            std::int64_t max_area = integer_or(_fw, 4, "blobs", "max_area", 0);
            if (min_area < 0 || max_area < 0)
                fail("blobs", "'min_area' and 'max_area' must be >= 0", error_type::ArgError);
            if (min_area > 0 && max_area > 0 && min_area > max_area)
                fail("blobs", "'min_area' must not exceed 'max_area'", error_type::ArgError);

            cv::Mat labels, stats, centroids;
            int nlabels = cv::connectedComponentsWithStats(*m, labels, stats, centroids,
                                                           static_cast<int>(conn), CV_32S);
            int count = nlabels > 0 ? nlabels - 1 : 0;

            alx::varvec items;
            items.reserve(static_cast<size_t>(count));
            for (int i = 1; i < nlabels; i++) {
                std::int64_t area = static_cast<std::int64_t>(stats.at<int>(i, cv::CC_STAT_AREA));
                if (min_area > 0 && area < min_area) continue;
                if (max_area > 0 && area > max_area) continue;
                alx::varmap item;
                item["label"] = alx::variant(static_cast<alx::int_64>(i));
                item["x"] = alx::variant(static_cast<alx::int_64>(stats.at<int>(i, cv::CC_STAT_LEFT)));
                item["y"] = alx::variant(static_cast<alx::int_64>(stats.at<int>(i, cv::CC_STAT_TOP)));
                item["width"] = alx::variant(static_cast<alx::int_64>(stats.at<int>(i, cv::CC_STAT_WIDTH)));
                item["height"] = alx::variant(static_cast<alx::int_64>(stats.at<int>(i, cv::CC_STAT_HEIGHT)));
                item["area"] = alx::variant(static_cast<alx::int_64>(area));
                item["cx"] = alx::variant(centroids.at<double>(i, 0));
                item["cy"] = alx::variant(centroids.at<double>(i, 1));
                items.push_back(alx::variant(std::move(item)));
            }

            alx::varmap out;
            out["count"] = alx::variant(static_cast<alx::int_64>(items.size()));
            out["items"] = alx::variant(std::move(items));
            if (with_labels) out["labels"] = wrap(std::move(labels));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_contours(fwrap& _fw) {
        guard("contours", [&] {
            cv::Mat* m = image(_fw, 0, "contours", "img");
            require_8uc1(*m, "contours", "img");
            int mode = contour_mode_of(text_or(_fw, 1, "contours", "mode", "external"), "contours");
            int method = contour_method_of(text_or(_fw, 2, "contours", "method", "simple"), "contours");

            std::vector<std::vector<cv::Point>> raw_contours;
            std::vector<cv::Vec4i> raw_hierarchy;
            cv::findContours(*m, raw_contours, raw_hierarchy, mode, method);

            alx::varvec contours;
            contours.reserve(raw_contours.size());
            for (const auto& c : raw_contours) {
                alx::varvec pts;
                pts.reserve(c.size());
                for (const cv::Point& p : c) {
                    alx::varvec xy;
                    xy.reserve(2);
                    xy.push_back(alx::variant(static_cast<alx::int_64>(p.x)));
                    xy.push_back(alx::variant(static_cast<alx::int_64>(p.y)));
                    pts.push_back(alx::variant(std::move(xy)));
                }
                contours.push_back(alx::variant(std::move(pts)));
            }

            alx::varvec hierarchy;
            hierarchy.reserve(raw_hierarchy.size());
            for (const cv::Vec4i& h : raw_hierarchy) {
                alx::varvec row;
                row.reserve(4);
                for (int k = 0; k < 4; k++) row.push_back(alx::variant(static_cast<alx::int_64>(h[k])));
                hierarchy.push_back(alx::variant(std::move(row)));
            }

            alx::varmap out;
            out["contours"] = alx::variant(std::move(contours));
            out["hierarchy"] = alx::variant(std::move(hierarchy));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_min_area_rect(fwrap& _fw) {
        guard("min_area_rect", [&] {
            std::vector<cv::Point2f> pts = parse_points_2f(req(_fw, 0, "min_area_rect", "points"),
                                                           "min_area_rect", "points", 3);
            cv::RotatedRect rr = cv::minAreaRect(pts);
            cv::Point2f corners[4];
            rr.points(corners);

            alx::varvec box;
            box.reserve(4);
            for (int i = 0; i < 4; i++) {
                alx::varvec xy;
                xy.reserve(2);
                xy.push_back(alx::variant(static_cast<double>(corners[i].x)));
                xy.push_back(alx::variant(static_cast<double>(corners[i].y)));
                box.push_back(alx::variant(std::move(xy)));
            }

            alx::varmap out;
            out["cx"] = alx::variant(static_cast<double>(rr.center.x));
            out["cy"] = alx::variant(static_cast<double>(rr.center.y));
            out["width"] = alx::variant(static_cast<double>(rr.size.width));
            out["height"] = alx::variant(static_cast<double>(rr.size.height));
            out["angle"] = alx::variant(static_cast<double>(rr.angle));
            out["points"] = alx::variant(std::move(box));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_fit_line(fwrap& _fw) {
        guard("fit_line", [&] {
            std::vector<cv::Point2f> pts = parse_points_2f(req(_fw, 0, "fit_line", "points"),
                                                           "fit_line", "points", 2);
            int dist = dist_type_of(text_or(_fw, 1, "fit_line", "dist", "l2"), "fit_line");
            double param = number_or(_fw, 2, "fit_line", "param", 0.0);
            double reps = number_or(_fw, 3, "fit_line", "reps", 0.01);
            double aeps = number_or(_fw, 4, "fit_line", "aeps", 0.01);
            if (!std::isfinite(param) || param < 0.0)
                fail("fit_line", "'param' must be finite and >= 0", error_type::ArgError);
            if (!std::isfinite(reps) || !std::isfinite(aeps) || reps < 0.0 || aeps < 0.0)
                fail("fit_line", "'reps' and 'aeps' must be finite and >= 0", error_type::ArgError);

            cv::Vec4f line;
            cv::fitLine(pts, line, dist, param, reps, aeps);
            double vx = static_cast<double>(line[0]);
            double vy = static_cast<double>(line[1]);
            double x0 = static_cast<double>(line[2]);
            double y0 = static_cast<double>(line[3]);
            double angle = std::atan2(vy, vx) * 180.0 / CV_PI;

            alx::varmap out;
            out["vx"] = alx::variant(vx);
            out["vy"] = alx::variant(vy);
            out["x0"] = alx::variant(x0);
            out["y0"] = alx::variant(y0);
            out["angle"] = alx::variant(angle);
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_approx_poly(fwrap& _fw) {
        guard("approx_poly", [&] {
            std::vector<cv::Point2f> pts = parse_points_2f(req(_fw, 0, "approx_poly", "points"),
                                                           "approx_poly", "points", 2);
            double eps = number(_fw, 1, "approx_poly", "epsilon");
            if (!std::isfinite(eps) || eps < 0.0)
                fail("approx_poly", "'epsilon' must be >= 0", error_type::ArgError);
            bool closed = boolean_or(_fw, 2, "approx_poly", "closed", true);

            std::vector<cv::Point2f> approx;
            cv::approxPolyDP(pts, approx, eps, closed);

            alx::varvec out;
            out.reserve(approx.size());
            for (const cv::Point2f& p : approx) {
                alx::varvec xy;
                xy.reserve(2);
                xy.push_back(alx::variant(static_cast<double>(p.x)));
                xy.push_back(alx::variant(static_cast<double>(p.y)));
                out.push_back(alx::variant(std::move(xy)));
            }
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_min_enclosing_circle(fwrap& _fw) {
        guard("min_enclosing_circle", [&] {
            std::vector<cv::Point2f> pts = parse_points_2f(req(_fw, 0, "min_enclosing_circle", "points"),
                                                           "min_enclosing_circle", "points", 1);
            cv::Point2f center;
            float radius = 0.0f;
            cv::minEnclosingCircle(pts, center, radius);

            alx::varmap out;
            out["cx"] = alx::variant(static_cast<double>(center.x));
            out["cy"] = alx::variant(static_cast<double>(center.y));
            out["radius"] = alx::variant(static_cast<double>(radius));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_fit_ellipse(fwrap& _fw) {
        guard("fit_ellipse", [&] {
            std::vector<cv::Point2f> pts = parse_points_2f(req(_fw, 0, "fit_ellipse", "points"),
                                                           "fit_ellipse", "points", 5);
            cv::RotatedRect rr = cv::fitEllipse(pts);

            alx::varmap out;
            out["cx"] = alx::variant(static_cast<double>(rr.center.x));
            out["cy"] = alx::variant(static_cast<double>(rr.center.y));
            out["width"] = alx::variant(static_cast<double>(rr.size.width));
            out["height"] = alx::variant(static_cast<double>(rr.size.height));
            out["angle"] = alx::variant(static_cast<double>(rr.angle));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_match_template(fwrap& _fw) {
        guard("match_template", [&] {
            cv::Mat* img = image(_fw, 0, "match_template", "img");
            cv::Mat* templ = image(_fw, 1, "match_template", "templ");
            if (img->type() != templ->type())
                fail("match_template", "'img' and 'templ' must have the same type", error_type::ArgError);
            if (img->depth() != CV_8U && img->depth() != CV_32F)
                fail("match_template", "images must be 8u or 32f", error_type::ArgError);
            if (templ->cols > img->cols || templ->rows > img->rows)
                fail("match_template", "'templ' must not be larger than 'img'", error_type::ArgError);

            int method = match_method_of(text_or(_fw, 2, "match_template", "method", "ccoeff_normed"),
                                         "match_template");
            bool with_heatmap = boolean_or(_fw, 3, "match_template", "with_heatmap", false);
            cv::Mat mask;
            if (_fw.size() > 4 && !_fw[4].null()) {
                cv::Mat* mp = image(_fw, 4, "match_template", "mask");
                if (mp->size() != templ->size())
                    fail("match_template", "'mask' size must match 'templ'", error_type::ArgError);
                mask = *mp;
            }

            cv::Mat result;
            if (mask.empty()) cv::matchTemplate(*img, *templ, result, method);
            else cv::matchTemplate(*img, *templ, result, method, mask);

            double min_val = 0.0, max_val = 0.0;
            cv::Point min_loc, max_loc;
            cv::minMaxLoc(result, &min_val, &max_val, &min_loc, &max_loc);

            bool use_min = (method == cv::TM_SQDIFF || method == cv::TM_SQDIFF_NORMED);
            cv::Point best_loc = use_min ? min_loc : max_loc;
            double best_score = use_min ? min_val : max_val;

            alx::varvec min_xy;
            min_xy.push_back(alx::variant(static_cast<alx::int_64>(min_loc.x)));
            min_xy.push_back(alx::variant(static_cast<alx::int_64>(min_loc.y)));
            alx::varvec max_xy;
            max_xy.push_back(alx::variant(static_cast<alx::int_64>(max_loc.x)));
            max_xy.push_back(alx::variant(static_cast<alx::int_64>(max_loc.y)));

            alx::varmap out;
            out["best_x"] = alx::variant(static_cast<alx::int_64>(best_loc.x));
            out["best_y"] = alx::variant(static_cast<alx::int_64>(best_loc.y));
            out["best_score"] = alx::variant(best_score);
            out["min_val"] = alx::variant(min_val);
            out["max_val"] = alx::variant(max_val);
            out["min_loc"] = alx::variant(std::move(min_xy));
            out["max_loc"] = alx::variant(std::move(max_xy));
            if (with_heatmap) out["heatmap"] = wrap(std::move(result));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_contour_area(fwrap& _fw) {
        guard("contour_area", [&] {
            std::vector<cv::Point2f> pts =
                parse_points_2f(req(_fw, 0, "contour_area", "points"), "contour_area", "points", 3);
            bool oriented = boolean_or(_fw, 1, "contour_area", "oriented", false);
            _fw.freturn(alx::variant(cv::contourArea(pts, oriented)));
        });
    }

    void fn_arc_length(fwrap& _fw) {
        guard("arc_length", [&] {
            std::vector<cv::Point2f> pts =
                parse_points_2f(req(_fw, 0, "arc_length", "points"), "arc_length", "points", 2);
            bool closed = boolean_or(_fw, 1, "arc_length", "closed", true);
            _fw.freturn(alx::variant(cv::arcLength(pts, closed)));
        });
    }

    void fn_bounding_rect(fwrap& _fw) {
        guard("bounding_rect", [&] {
            std::vector<cv::Point2f> pts =
                parse_points_2f(req(_fw, 0, "bounding_rect", "points"), "bounding_rect", "points", 1);
            cv::Rect r = cv::boundingRect(pts);
            alx::varmap out;
            out["x"] = alx::variant(static_cast<alx::int_64>(r.x));
            out["y"] = alx::variant(static_cast<alx::int_64>(r.y));
            out["width"] = alx::variant(static_cast<alx::int_64>(r.width));
            out["height"] = alx::variant(static_cast<alx::int_64>(r.height));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_convex_hull(fwrap& _fw) {
        guard("convex_hull", [&] {
            std::vector<cv::Point2f> pts =
                parse_points_2f(req(_fw, 0, "convex_hull", "points"), "convex_hull", "points", 3);
            bool return_points = boolean_or(_fw, 1, "convex_hull", "return_points", true);
            bool clockwise = boolean_or(_fw, 2, "convex_hull", "clockwise", false);

            alx::varvec out;
            if (return_points) {
                std::vector<cv::Point2f> hull;
                cv::convexHull(pts, hull, clockwise, true);
                out.reserve(hull.size());
                for (const cv::Point2f& p : hull) {
                    alx::varvec xy;
                    xy.reserve(2);
                    xy.push_back(alx::variant(static_cast<double>(p.x)));
                    xy.push_back(alx::variant(static_cast<double>(p.y)));
                    out.push_back(alx::variant(std::move(xy)));
                }
            } else {
                std::vector<int> hull;
                cv::convexHull(pts, hull, clockwise, false);
                out.reserve(hull.size());
                for (int idx : hull) out.push_back(alx::variant(static_cast<alx::int_64>(idx)));
            }
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_convexity_defects(fwrap& _fw) {
        guard("convexity_defects", [&] {
            std::vector<cv::Point> pts =
                parse_points_2i(req(_fw, 0, "convexity_defects", "points"), "convexity_defects", "points", 4);
            std::vector<int> hull_idx;
            cv::convexHull(pts, hull_idx, false, false);

            alx::varvec out;
            if (hull_idx.size() >= 3) {
                std::vector<cv::Vec4i> defects;
                cv::convexityDefects(pts, hull_idx, defects);
                out.reserve(defects.size());
                for (const cv::Vec4i& d : defects) {
                    auto pt_vec = [&](int idx) {
                        alx::varvec xy;
                        xy.reserve(2);
                        xy.push_back(alx::variant(static_cast<alx::int_64>(pts[static_cast<size_t>(idx)].x)));
                        xy.push_back(alx::variant(static_cast<alx::int_64>(pts[static_cast<size_t>(idx)].y)));
                        return xy;
                    };
                    alx::varmap item;
                    item["start_idx"] = alx::variant(static_cast<alx::int_64>(d[0]));
                    item["end_idx"] = alx::variant(static_cast<alx::int_64>(d[1]));
                    item["far_idx"] = alx::variant(static_cast<alx::int_64>(d[2]));
                    item["start"] = alx::variant(pt_vec(d[0]));
                    item["end"] = alx::variant(pt_vec(d[1]));
                    item["far"] = alx::variant(pt_vec(d[2]));
                    item["depth"] = alx::variant(static_cast<double>(d[3]) / 256.0);
                    out.push_back(alx::variant(std::move(item)));
                }
            }
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_moments(fwrap& _fw) {
        guard("moments", [&] {
            const alx::variant& src = req(_fw, 0, "moments", "src");
            bool binary = boolean_or(_fw, 1, "moments", "binary", false);

            cv::Moments mo;
            if (src.is<alx::anyptr>()) {
                cv::Mat* m = image(_fw, 0, "moments", "src");
                if (m->channels() != 1)
                    fail("moments", "'src' image must be single-channel", error_type::ArgError);
                mo = cv::moments(*m, binary);
            } else {
                std::vector<cv::Point2f> pts = parse_points_2f(src, "moments", "src", 3);
                mo = cv::moments(pts, false);
            }

            double hu[7] = {};
            cv::HuMoments(mo, hu);
            alx::varvec hu_vec;
            hu_vec.reserve(7);
            for (int i = 0; i < 7; i++) hu_vec.push_back(alx::variant(hu[i]));

            alx::varmap out;
            out["m00"] = alx::variant(mo.m00);
            out["m10"] = alx::variant(mo.m10);
            out["m01"] = alx::variant(mo.m01);
            out["m20"] = alx::variant(mo.m20);
            out["m11"] = alx::variant(mo.m11);
            out["m02"] = alx::variant(mo.m02);
            out["m30"] = alx::variant(mo.m30);
            out["m21"] = alx::variant(mo.m21);
            out["m12"] = alx::variant(mo.m12);
            out["m03"] = alx::variant(mo.m03);
            out["mu20"] = alx::variant(mo.mu20);
            out["mu11"] = alx::variant(mo.mu11);
            out["mu02"] = alx::variant(mo.mu02);
            out["mu30"] = alx::variant(mo.mu30);
            out["mu21"] = alx::variant(mo.mu21);
            out["mu12"] = alx::variant(mo.mu12);
            out["mu03"] = alx::variant(mo.mu03);
            out["nu20"] = alx::variant(mo.nu20);
            out["nu11"] = alx::variant(mo.nu11);
            out["nu02"] = alx::variant(mo.nu02);
            out["nu30"] = alx::variant(mo.nu30);
            out["nu21"] = alx::variant(mo.nu21);
            out["nu12"] = alx::variant(mo.nu12);
            out["nu03"] = alx::variant(mo.nu03);
            out["cx"] = alx::variant(mo.m00 != 0.0 ? mo.m10 / mo.m00 : 0.0);
            out["cy"] = alx::variant(mo.m00 != 0.0 ? mo.m01 / mo.m00 : 0.0);
            out["hu"] = alx::variant(std::move(hu_vec));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_point_polygon_test(fwrap& _fw) {
        guard("point_polygon_test", [&] {
            std::vector<cv::Point2f> pts =
                parse_points_2f(req(_fw, 0, "point_polygon_test", "points"), "point_polygon_test", "points", 3);
            cv::Point2f pt = parse_point_2f(req(_fw, 1, "point_polygon_test", "pt"), "point_polygon_test", "pt");
            bool measure_dist = boolean_or(_fw, 2, "point_polygon_test", "measure_dist", false);
            _fw.freturn(alx::variant(cv::pointPolygonTest(pts, pt, measure_dist)));
        });
    }

    struct Line2D {
        double x0 = 0.0;
        double y0 = 0.0;
        double dx = 0.0;
        double dy = 0.0;
    };

    Line2D parse_line_2d(const alx::variant& _v, const char* _fn, const char* _name) {
        double x0 = 0.0, y0 = 0.0, vx = 0.0, vy = 0.0;
        if (_v.is<alx::varmap>()) {
            const alx::varmap& m = _v.to<alx::varmap>();
            auto has = [&](const char* _k) { return m.find(_k) != m.end(); };
            auto get = [&](const char* _k) -> const alx::variant& { return *m.find(_k)->second; };
            if (has("vx") && has("vy") && has("x0") && has("y0")) {
                vx = num_val(get("vx"), _fn, _name);
                vy = num_val(get("vy"), _fn, _name);
                x0 = num_val(get("x0"), _fn, _name);
                y0 = num_val(get("y0"), _fn, _name);
            } else if (has("x1") && has("y1") && has("x2") && has("y2")) {
                x0 = num_val(get("x1"), _fn, _name);
                y0 = num_val(get("y1"), _fn, _name);
                vx = num_val(get("x2"), _fn, _name) - x0;
                vy = num_val(get("y2"), _fn, _name) - y0;
            } else {
                fail(_fn, std::string("'") + _name + "' map must contain {vx,vy,x0,y0} or {x1,y1,x2,y2}",
                     error_type::ArgError);
            }
        } else if (_v.is<alx::varvec>()) {
            const alx::varvec& arr = _v.to<alx::varvec>();
            if (arr.size() != 4)
                fail(_fn, std::string("'") + _name + "' vec must have 4 elements [vx, vy, x0, y0]",
                     error_type::ArgError);
            vx = num_val(arr[0], _fn, _name);
            vy = num_val(arr[1], _fn, _name);
            x0 = num_val(arr[2], _fn, _name);
            y0 = num_val(arr[3], _fn, _name);
        } else {
            fail(_fn, std::string("'") + _name + "' expected line map or [vx, vy, x0, y0]", error_type::TypeError);
        }
        double len = std::hypot(vx, vy);
        if (len < 1e-12) fail(_fn, std::string("'") + _name + "' has zero direction", error_type::ArgError);
        return Line2D{x0, y0, vx / len, vy / len};
    }

    void fn_hough_lines(fwrap& _fw) {
        guard("hough_lines", [&] {
            cv::Mat* m = image(_fw, 0, "hough_lines", "img");
            require_8uc1(*m, "hough_lines", "img");
            double rho = number_or(_fw, 1, "hough_lines", "rho", 1.0);
            double theta = number_or(_fw, 2, "hough_lines", "theta", CV_PI / 180.0);
            int thr = positive_int_or(_fw, 3, "hough_lines", "threshold", 100);
            double srn = number_or(_fw, 4, "hough_lines", "srn", 0.0);
            double stn = number_or(_fw, 5, "hough_lines", "stn", 0.0);
            double min_theta = number_or(_fw, 6, "hough_lines", "min_theta", 0.0);
            double max_theta = number_or(_fw, 7, "hough_lines", "max_theta", CV_PI);
            if (!std::isfinite(rho) || rho <= 0.0) fail("hough_lines", "'rho' must be > 0", error_type::ArgError);
            if (!std::isfinite(theta) || theta <= 0.0)
                fail("hough_lines", "'theta' must be > 0", error_type::ArgError);
            if (!std::isfinite(srn) || srn < 0.0 || !std::isfinite(stn) || stn < 0.0)
                fail("hough_lines", "'srn'/'stn' must be >= 0", error_type::ArgError);
            if (!std::isfinite(min_theta) || !std::isfinite(max_theta) || min_theta > max_theta)
                fail("hough_lines", "invalid theta range", error_type::ArgError);

            std::vector<cv::Vec2f> lines;
            cv::HoughLines(*m, lines, rho, theta, thr, srn, stn, min_theta, max_theta);
            alx::varvec out;
            out.reserve(lines.size());
            for (const cv::Vec2f& l : lines) {
                alx::varmap item;
                item["rho"] = alx::variant(static_cast<double>(l[0]));
                item["theta"] = alx::variant(static_cast<double>(l[1]));
                out.push_back(alx::variant(std::move(item)));
            }
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_hough_lines_p(fwrap& _fw) {
        guard("hough_lines_p", [&] {
            cv::Mat* m = image(_fw, 0, "hough_lines_p", "img");
            require_8uc1(*m, "hough_lines_p", "img");
            double rho = number_or(_fw, 1, "hough_lines_p", "rho", 1.0);
            double theta = number_or(_fw, 2, "hough_lines_p", "theta", CV_PI / 180.0);
            int thr = positive_int_or(_fw, 3, "hough_lines_p", "threshold", 50);
            double min_len = number_or(_fw, 4, "hough_lines_p", "min_len", 0.0);
            double max_gap = number_or(_fw, 5, "hough_lines_p", "max_gap", 0.0);
            if (!std::isfinite(rho) || rho <= 0.0) fail("hough_lines_p", "'rho' must be > 0", error_type::ArgError);
            if (!std::isfinite(theta) || theta <= 0.0)
                fail("hough_lines_p", "'theta' must be > 0", error_type::ArgError);
            if (!std::isfinite(min_len) || min_len < 0.0)
                fail("hough_lines_p", "'min_len' must be >= 0", error_type::ArgError);
            if (!std::isfinite(max_gap) || max_gap < 0.0)
                fail("hough_lines_p", "'max_gap' must be >= 0", error_type::ArgError);

            std::vector<cv::Vec4i> segs;
            cv::HoughLinesP(*m, segs, rho, theta, thr, min_len, max_gap);
            alx::varvec out;
            out.reserve(segs.size());
            for (const cv::Vec4i& s : segs) {
                alx::varmap item;
                item["x1"] = alx::variant(static_cast<alx::int_64>(s[0]));
                item["y1"] = alx::variant(static_cast<alx::int_64>(s[1]));
                item["x2"] = alx::variant(static_cast<alx::int_64>(s[2]));
                item["y2"] = alx::variant(static_cast<alx::int_64>(s[3]));
                out.push_back(alx::variant(std::move(item)));
            }
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_hough_circles(fwrap& _fw) {
        guard("hough_circles", [&] {
            cv::Mat* m = image(_fw, 0, "hough_circles", "img");
            require_8uc1(*m, "hough_circles", "img");
            const char* m_str = text_or(_fw, 1, "hough_circles", "method", "gradient");
            int method = cv::HOUGH_GRADIENT;
            if (std::strcmp(m_str, "gradient") == 0)
                method = cv::HOUGH_GRADIENT;
            else if (std::strcmp(m_str, "gradient_alt") == 0)
                method = cv::HOUGH_GRADIENT_ALT;
            else
                fail("hough_circles", std::string("unknown method '") + m_str + "'", error_type::ArgError);

            double dp = number_or(_fw, 2, "hough_circles", "dp", method == cv::HOUGH_GRADIENT_ALT ? 1.5 : 1.0);
            double min_dist = number_or(_fw, 3, "hough_circles", "min_dist", 20.0);
            double p1 = number_or(_fw, 4, "hough_circles", "param1", 100.0);
            double p2 = number_or(_fw, 5, "hough_circles", "param2", method == cv::HOUGH_GRADIENT_ALT ? 0.85 : 30.0);
            std::int64_t min_r = integer_or(_fw, 6, "hough_circles", "min_r", 0);
            std::int64_t max_r = integer_or(_fw, 7, "hough_circles", "max_r", 0);
            if (!std::isfinite(dp) || dp <= 0.0) fail("hough_circles", "'dp' must be > 0", error_type::ArgError);
            if (!std::isfinite(min_dist) || min_dist <= 0.0)
                fail("hough_circles", "'min_dist' must be > 0", error_type::ArgError);
            if (!std::isfinite(p1) || p1 <= 0.0) fail("hough_circles", "'param1' must be > 0", error_type::ArgError);
            if (!std::isfinite(p2) || p2 <= 0.0) fail("hough_circles", "'param2' must be > 0", error_type::ArgError);
            if (method == cv::HOUGH_GRADIENT_ALT && p2 > 1.0)
                fail("hough_circles", "'param2' must be in (0, 1] for gradient_alt", error_type::ArgError);
            if (min_r < 0 || max_r < 0 || min_r > INT_MAX || max_r > INT_MAX || (max_r > 0 && max_r < min_r))
                fail("hough_circles", "invalid radius range", error_type::ArgError);

            std::vector<cv::Vec3f> circles;
            cv::HoughCircles(*m, circles, method, dp, min_dist, p1, p2, static_cast<int>(min_r),
                             static_cast<int>(max_r));
            alx::varvec out;
            out.reserve(circles.size());
            for (const cv::Vec3f& c : circles) {
                alx::varmap item;
                item["x"] = alx::variant(static_cast<double>(c[0]));
                item["y"] = alx::variant(static_cast<double>(c[1]));
                item["r"] = alx::variant(static_cast<double>(c[2]));
                out.push_back(alx::variant(std::move(item)));
            }
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_detect_lines_lsd(fwrap& _fw) {
        guard("detect_lines_lsd", [&] {
            cv::Mat* m = image(_fw, 0, "detect_lines_lsd", "img");
            require_8uc1(*m, "detect_lines_lsd", "img");
            const char* r_str = text_or(_fw, 1, "detect_lines_lsd", "refine", "std");
            int refine = cv::LSD_REFINE_STD;
            if (std::strcmp(r_str, "std") == 0)
                refine = cv::LSD_REFINE_STD;
            else if (std::strcmp(r_str, "adv") == 0)
                refine = cv::LSD_REFINE_ADV;
            else if (std::strcmp(r_str, "none") == 0)
                refine = cv::LSD_REFINE_NONE;
            else
                fail("detect_lines_lsd", std::string("unknown refine mode '") + r_str + "'", error_type::ArgError);

            cv::Ptr<cv::LineSegmentDetector> lsd = cv::createLineSegmentDetector(refine);
            std::vector<cv::Vec4f> lines;
            std::vector<double> widths;
            lsd->detect(*m, lines, widths);
            alx::varvec out;
            out.reserve(lines.size());
            for (size_t i = 0; i < lines.size(); i++) {
                alx::varmap item;
                item["x1"] = alx::variant(static_cast<double>(lines[i][0]));
                item["y1"] = alx::variant(static_cast<double>(lines[i][1]));
                item["x2"] = alx::variant(static_cast<double>(lines[i][2]));
                item["y2"] = alx::variant(static_cast<double>(lines[i][3]));
                item["width"] = alx::variant(i < widths.size() ? widths[i] : 0.0);
                out.push_back(alx::variant(std::move(item)));
            }
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_match_shapes(fwrap& _fw) {
        guard("match_shapes", [&] {
            std::vector<cv::Point2f> p1 =
                parse_points_2f(req(_fw, 0, "match_shapes", "points1"), "match_shapes", "points1", 3);
            std::vector<cv::Point2f> p2 =
                parse_points_2f(req(_fw, 1, "match_shapes", "points2"), "match_shapes", "points2", 3);
            const char* m_str = text_or(_fw, 2, "match_shapes", "method", "i1");
            int method = cv::CONTOURS_MATCH_I1;
            if (std::strcmp(m_str, "i1") == 0)
                method = cv::CONTOURS_MATCH_I1;
            else if (std::strcmp(m_str, "i2") == 0)
                method = cv::CONTOURS_MATCH_I2;
            else if (std::strcmp(m_str, "i3") == 0)
                method = cv::CONTOURS_MATCH_I3;
            else
                fail("match_shapes", std::string("unknown method '") + m_str + "'", error_type::ArgError);
            _fw.freturn(alx::variant(cv::matchShapes(p1, p2, method, 0.0)));
        });
    }

    void fn_intersect_lines(fwrap& _fw) {
        guard("intersect_lines", [&] {
            Line2D a = parse_line_2d(req(_fw, 0, "intersect_lines", "line1"), "intersect_lines", "line1");
            Line2D b = parse_line_2d(req(_fw, 1, "intersect_lines", "line2"), "intersect_lines", "line2");
            double det = a.dx * b.dy - a.dy * b.dx;
            double dot = std::fabs(a.dx * b.dx + a.dy * b.dy);
            if (dot > 1.0) dot = 1.0;
            double angle_deg = std::acos(dot) * (180.0 / CV_PI);

            alx::varmap out;
            if (std::fabs(det) < 1e-12) {
                out["ok"] = alx::variant(false);
                out["x"] = alx::variant(0.0);
                out["y"] = alx::variant(0.0);
                out["angle"] = alx::variant(angle_deg);
            } else {
                double t = ((b.x0 - a.x0) * b.dy - (b.y0 - a.y0) * b.dx) / det;
                out["ok"] = alx::variant(true);
                out["x"] = alx::variant(a.x0 + t * a.dx);
                out["y"] = alx::variant(a.y0 + t * a.dy);
                out["angle"] = alx::variant(angle_deg);
            }
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_point_line_dist(fwrap& _fw) {
        guard("point_line_dist", [&] {
            cv::Point2f pt = parse_point_2f(req(_fw, 0, "point_line_dist", "pt"), "point_line_dist", "pt");
            Line2D l = parse_line_2d(req(_fw, 1, "point_line_dist", "line"), "point_line_dist", "line");
            double d = std::fabs((static_cast<double>(pt.x) - l.x0) * l.dy - (static_cast<double>(pt.y) - l.y0) * l.dx);
            _fw.freturn(alx::variant(d));
        });
    }

} // namespace

namespace axc_cv {

    void register_shape(fwrap& _fw) {
        _fw.bind("blobs", fn_blobs, "shape");
        _fw.bind("contours", fn_contours, "shape");
        _fw.bind("min_area_rect", fn_min_area_rect, "shape");
        _fw.bind("fit_line", fn_fit_line, "shape");
        _fw.bind("approx_poly", fn_approx_poly, "shape");
        _fw.bind("min_enclosing_circle", fn_min_enclosing_circle, "shape");
        _fw.bind("fit_ellipse", fn_fit_ellipse, "shape");
        _fw.bind("match_template", fn_match_template, "shape");
        _fw.bind("contour_area", fn_contour_area, "shape");
        _fw.bind("arc_length", fn_arc_length, "shape");
        _fw.bind("bounding_rect", fn_bounding_rect, "shape");
        _fw.bind("convex_hull", fn_convex_hull, "shape");
        _fw.bind("convexity_defects", fn_convexity_defects, "shape");
        _fw.bind("moments", fn_moments, "shape");
        _fw.bind("point_polygon_test", fn_point_polygon_test, "shape");
        _fw.bind("hough_lines", fn_hough_lines, "shape");
        _fw.bind("hough_lines_p", fn_hough_lines_p, "shape");
        _fw.bind("hough_circles", fn_hough_circles, "shape");
        _fw.bind("detect_lines_lsd", fn_detect_lines_lsd, "shape");
        _fw.bind("match_shapes", fn_match_shapes, "shape");
        _fw.bind("intersect_lines", fn_intersect_lines, "shape");
        _fw.bind("point_line_dist", fn_point_line_dist, "shape");
    }

} // namespace axc_cv
