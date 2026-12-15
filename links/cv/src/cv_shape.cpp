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

    void fn_min_enclosing_triangle(fwrap& _fw) {
        guard("min_enclosing_triangle", [&] {
            std::vector<cv::Point2f> pts = parse_points_2f(req(_fw, 0, "min_enclosing_triangle", "points"),
                                                           "min_enclosing_triangle", "points", 3);
            std::vector<cv::Point2f> tri;
            double area = cv::minEnclosingTriangle(pts, tri);

            alx::varvec vpts;
            vpts.reserve(tri.size());
            for (const cv::Point2f& p : tri) {
                alx::varvec xy;
                xy.reserve(2);
                xy.push_back(alx::variant(static_cast<double>(p.x)));
                xy.push_back(alx::variant(static_cast<double>(p.y)));
                vpts.push_back(alx::variant(std::move(xy)));
            }

            alx::varmap out;
            out["area"] = alx::variant(area);
            out["points"] = alx::variant(std::move(vpts));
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

    struct Seg2D {
        double x1 = 0.0, y1 = 0.0, x2 = 0.0, y2 = 0.0;
    };

    Seg2D parse_seg_2d(const alx::variant& _v, const char* _fn, const char* _name) {
        Seg2D s;
        if (_v.is<alx::varmap>()) {
            const alx::varmap& m = _v.to<alx::varmap>();
            auto get = [&](const char* _k) -> double {
                auto it = m.find(_k);
                if (it == m.end())
                    fail(_fn, std::string("'") + _name + "' missing '" + _k + "'", error_type::ArgError);
                return num_val(*it->second, _fn, _name);
            };
            s.x1 = get("x1");
            s.y1 = get("y1");
            s.x2 = get("x2");
            s.y2 = get("y2");
        } else if (_v.is<alx::varvec>()) {
            const alx::varvec& arr = _v.to<alx::varvec>();
            if (arr.size() == 2) {
                cv::Point2f p1 = parse_point_2f(arr[0], _fn, _name);
                cv::Point2f p2 = parse_point_2f(arr[1], _fn, _name);
                s.x1 = p1.x;
                s.y1 = p1.y;
                s.x2 = p2.x;
                s.y2 = p2.y;
            } else if (arr.size() == 4) {
                s.x1 = num_val(arr[0], _fn, _name);
                s.y1 = num_val(arr[1], _fn, _name);
                s.x2 = num_val(arr[2], _fn, _name);
                s.y2 = num_val(arr[3], _fn, _name);
            } else {
                fail(_fn, std::string("'") + _name + "' vec must be [[x1,y1],[x2,y2]] or [x1,y1,x2,y2]",
                     error_type::ArgError);
            }
        } else {
            fail(_fn, std::string("'") + _name + "' expected segment map or vec", error_type::TypeError);
        }
        return s;
    }

    struct Circle2D {
        double cx = 0.0, cy = 0.0, r = 0.0;
    };

    Circle2D parse_circle_2d(const alx::variant& _v, const char* _fn, const char* _name) {
        Circle2D c;
        if (_v.is<alx::varmap>()) {
            const alx::varmap& m = _v.to<alx::varmap>();
            auto get2 = [&](const char* _k1, const char* _k2) -> double {
                auto it = m.find(_k1);
                if (it == m.end() && _k2) it = m.find(_k2);
                if (it == m.end())
                    fail(_fn, std::string("'") + _name + "' missing '" + _k1 + "'", error_type::ArgError);
                return num_val(*it->second, _fn, _name);
            };
            c.cx = get2("cx", "x");
            c.cy = get2("cy", "y");
            c.r = get2("radius", "r");
        } else if (_v.is<alx::varvec>()) {
            const alx::varvec& arr = _v.to<alx::varvec>();
            if (arr.size() != 3)
                fail(_fn, std::string("'") + _name + "' vec must be [cx, cy, r]", error_type::ArgError);
            c.cx = num_val(arr[0], _fn, _name);
            c.cy = num_val(arr[1], _fn, _name);
            c.r = num_val(arr[2], _fn, _name);
        } else {
            fail(_fn, std::string("'") + _name + "' expected circle map or [cx, cy, r]", error_type::TypeError);
        }
        if (c.r < 0.0) fail(_fn, std::string("'") + _name + "' radius must be >= 0", error_type::ArgError);
        return c;
    }

    cv::RotatedRect parse_rotated_rect(const alx::variant& _v, const char* _fn, const char* _name) {
        if (!_v.is<alx::varmap>())
            fail(_fn, std::string("'") + _name + "' expected map {cx, cy, width, height, angle}",
                 error_type::TypeError);
        const alx::varmap& m = _v.to<alx::varmap>();
        auto get = [&](const char* _k) -> float {
            auto it = m.find(_k);
            if (it == m.end())
                fail(_fn, std::string("'") + _name + "' missing '" + _k + "'", error_type::ArgError);
            return static_cast<float>(num_val(*it->second, _fn, _name));
        };
        float cx = get("cx");
        float cy = get("cy");
        float w = get("width");
        float h = get("height");
        float ang = get("angle");
        if (w < 0.0f || h < 0.0f)
            fail(_fn, std::string("'") + _name + "' width/height must be >= 0", error_type::ArgError);
        return cv::RotatedRect(cv::Point2f(cx, cy), cv::Size2f(w, h), ang);
    }

    void fn_is_contour_convex(fwrap& _fw) {
        guard("is_contour_convex", [&] {
            std::vector<cv::Point2f> pts =
                parse_points_2f(req(_fw, 0, "is_contour_convex", "points"), "is_contour_convex", "points", 3);
            _fw.freturn(alx::variant(cv::isContourConvex(pts)));
        });
    }

    void fn_rotated_rect_intersection(fwrap& _fw) {
        guard("rotated_rect_intersection", [&] {
            cv::RotatedRect r1 = parse_rotated_rect(req(_fw, 0, "rotated_rect_intersection", "rect1"),
                                                    "rotated_rect_intersection", "rect1");
            cv::RotatedRect r2 = parse_rotated_rect(req(_fw, 1, "rotated_rect_intersection", "rect2"),
                                                    "rotated_rect_intersection", "rect2");
            std::vector<cv::Point2f> inter;
            int res = cv::rotatedRectangleIntersection(r1, r2, inter);
            const char* tstr = "none";
            if (res == cv::INTERSECT_PARTIAL) tstr = "partial";
            else if (res == cv::INTERSECT_FULL) tstr = "full";

            double inter_area = 0.0;
            alx::varvec vpts;
            if (res != cv::INTERSECT_NONE && inter.size() >= 3) {
                std::vector<cv::Point2f> ordered;
                cv::convexHull(inter, ordered, false, true);
                inter_area = cv::contourArea(ordered);
                vpts.reserve(ordered.size());
                for (const cv::Point2f& p : ordered) {
                    alx::varvec xy;
                    xy.reserve(2);
                    xy.push_back(alx::variant(static_cast<double>(p.x)));
                    xy.push_back(alx::variant(static_cast<double>(p.y)));
                    vpts.push_back(alx::variant(std::move(xy)));
                }
            }
            double a1 = static_cast<double>(r1.size.width) * static_cast<double>(r1.size.height);
            double a2 = static_cast<double>(r2.size.width) * static_cast<double>(r2.size.height);
            double uni = a1 + a2 - inter_area;
            double iou = uni > 1e-12 ? inter_area / uni : 0.0;

            alx::varmap out;
            out["kind"] = alx::variant(std::string(tstr));
            out["area"] = alx::variant(inter_area);
            out["iou"] = alx::variant(iou);
            out["points"] = alx::variant(std::move(vpts));
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_clip_line(fwrap& _fw) {
        guard("clip_line", [&] {
            int w = dimension(_fw, 0, "clip_line", "width");
            int h = dimension(_fw, 1, "clip_line", "height");
            Line2D l = parse_line_2d(req(_fw, 2, "clip_line", "line"), "clip_line", "line");
            double xmin = 0.0, ymin = 0.0, xmax = static_cast<double>(w - 1), ymax = static_cast<double>(h - 1);
            double t0 = -1e18, t1 = 1e18;
            auto clip = [&](double p, double q) -> bool {
                if (std::fabs(p) < 1e-12) return q >= 0.0;
                double r = q / p;
                if (p < 0.0) {
                    if (r > t1) return false;
                    if (r > t0) t0 = r;
                } else {
                    if (r < t0) return false;
                    if (r < t1) t1 = r;
                }
                return true;
            };
            bool ok = clip(-l.dx, l.x0 - xmin) && clip(l.dx, xmax - l.x0) &&
                      clip(-l.dy, l.y0 - ymin) && clip(l.dy, ymax - l.y0);
            alx::varmap out;
            out["ok"] = alx::variant(ok);
            if (ok) {
                out["x1"] = alx::variant(l.x0 + t0 * l.dx);
                out["y1"] = alx::variant(l.y0 + t0 * l.dy);
                out["x2"] = alx::variant(l.x0 + t1 * l.dx);
                out["y2"] = alx::variant(l.y0 + t1 * l.dy);
            } else {
                out["x1"] = alx::variant(0.0);
                out["y1"] = alx::variant(0.0);
                out["x2"] = alx::variant(0.0);
                out["y2"] = alx::variant(0.0);
            }
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_point_dist(fwrap& _fw) {
        guard("point_dist", [&] {
            cv::Point2f p1 = parse_point_2f(req(_fw, 0, "point_dist", "p1"), "point_dist", "p1");
            cv::Point2f p2 = parse_point_2f(req(_fw, 1, "point_dist", "p2"), "point_dist", "p2");
            _fw.freturn(alx::variant(std::hypot(static_cast<double>(p2.x - p1.x), static_cast<double>(p2.y - p1.y))));
        });
    }

    void fn_point_seg_dist(fwrap& _fw) {
        guard("point_seg_dist", [&] {
            cv::Point2f pt = parse_point_2f(req(_fw, 0, "point_seg_dist", "pt"), "point_seg_dist", "pt");
            Seg2D s = parse_seg_2d(req(_fw, 1, "point_seg_dist", "seg"), "point_seg_dist", "seg");
            double dx = s.x2 - s.x1;
            double dy = s.y2 - s.y1;
            double len2 = dx * dx + dy * dy;
            double t = 0.0;
            if (len2 > 1e-12) {
                t = ((static_cast<double>(pt.x) - s.x1) * dx + (static_cast<double>(pt.y) - s.y1) * dy) / len2;
                if (t < 0.0) t = 0.0;
                else if (t > 1.0) t = 1.0;
            }
            double cx = s.x1 + t * dx;
            double cy = s.y1 + t * dy;
            double d = std::hypot(static_cast<double>(pt.x) - cx, static_cast<double>(pt.y) - cy);
            alx::varmap out;
            out["dist"] = alx::variant(d);
            out["x"] = alx::variant(cx);
            out["y"] = alx::variant(cy);
            out["t"] = alx::variant(t);
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_project_point_line(fwrap& _fw) {
        guard("project_point_line", [&] {
            cv::Point2f pt = parse_point_2f(req(_fw, 0, "project_point_line", "pt"), "project_point_line", "pt");
            Line2D l = parse_line_2d(req(_fw, 1, "project_point_line", "line"), "project_point_line", "line");
            double rx = static_cast<double>(pt.x) - l.x0;
            double ry = static_cast<double>(pt.y) - l.y0;
            double proj = rx * l.dx + ry * l.dy;
            double fx = l.x0 + proj * l.dx;
            double fy = l.y0 + proj * l.dy;
            double d = std::hypot(static_cast<double>(pt.x) - fx, static_cast<double>(pt.y) - fy);
            alx::varmap out;
            out["x"] = alx::variant(fx);
            out["y"] = alx::variant(fy);
            out["dist"] = alx::variant(d);
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_intersect_segments(fwrap& _fw) {
        guard("intersect_segments", [&] {
            Seg2D a = parse_seg_2d(req(_fw, 0, "intersect_segments", "seg1"), "intersect_segments", "seg1");
            Seg2D b = parse_seg_2d(req(_fw, 1, "intersect_segments", "seg2"), "intersect_segments", "seg2");
            double adx = a.x2 - a.x1, ady = a.y2 - a.y1;
            double bdx = b.x2 - b.x1, bdy = b.y2 - b.y1;
            double alen = std::hypot(adx, ady);
            double blen = std::hypot(bdx, bdy);
            if (alen < 1e-12 || blen < 1e-12)
                fail("intersect_segments", "segment has zero length", error_type::ArgError);
            double det = adx * bdy - ady * bdx;
            double dot = std::fabs((adx * bdx + ady * bdy) / (alen * blen));
            if (dot > 1.0) dot = 1.0;
            double angle_deg = std::acos(dot) * (180.0 / CV_PI);

            alx::varmap out;
            if (std::fabs(det) < 1e-12) {
                out["ok"] = alx::variant(false);
                out["x"] = alx::variant(0.0);
                out["y"] = alx::variant(0.0);
                out["angle"] = alx::variant(angle_deg);
            } else {
                double rx = b.x1 - a.x1, ry = b.y1 - a.y1;
                double t = (rx * bdy - ry * bdx) / det;
                double u = (rx * ady - ry * adx) / det;
                bool hit = (t >= -1e-9 && t <= 1.0 + 1e-9 && u >= -1e-9 && u <= 1.0 + 1e-9);
                out["ok"] = alx::variant(hit);
                out["x"] = alx::variant(hit ? a.x1 + t * adx : 0.0);
                out["y"] = alx::variant(hit ? a.y1 + t * ady : 0.0);
                out["angle"] = alx::variant(angle_deg);
            }
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_fit_circle(fwrap& _fw) {
        guard("fit_circle", [&] {
            std::vector<cv::Point2f> pts =
                parse_points_2f(req(_fw, 0, "fit_circle", "points"), "fit_circle", "points", 3);
            double mx = 0.0, my = 0.0;
            for (const cv::Point2f& p : pts) {
                mx += p.x;
                my += p.y;
            }
            mx /= static_cast<double>(pts.size());
            my /= static_cast<double>(pts.size());

            // Centered Kasa least-squares circle fit
            double suu = 0.0, suv = 0.0, svv = 0.0, suuu = 0.0, svvv = 0.0, suvv = 0.0, svuu = 0.0;
            for (const cv::Point2f& p : pts) {
                double u = static_cast<double>(p.x) - mx;
                double v = static_cast<double>(p.y) - my;
                suu += u * u;
                suv += u * v;
                svv += v * v;
                suuu += u * u * u;
                svvv += v * v * v;
                suvv += u * v * v;
                svuu += v * u * u;
            }
            double det = suu * svv - suv * suv;
            if (std::fabs(det) < 1e-12)
                fail("fit_circle", "points are collinear or degenerate", error_type::ArgError);
            double rhs1 = 0.5 * (suuu + suvv);
            double rhs2 = 0.5 * (svvv + svuu);
            double uc = (rhs1 * svv - rhs2 * suv) / det;
            double vc = (suu * rhs2 - suv * rhs1) / det;
            double cx = mx + uc;
            double cy = my + vc;
            double r = std::sqrt(uc * uc + vc * vc + (suu + svv) / static_cast<double>(pts.size()));

            double err2 = 0.0;
            for (const cv::Point2f& p : pts) {
                double dr = std::hypot(static_cast<double>(p.x) - cx, static_cast<double>(p.y) - cy) - r;
                err2 += dr * dr;
            }
            double rms = std::sqrt(err2 / static_cast<double>(pts.size()));

            alx::varmap out;
            out["cx"] = alx::variant(cx);
            out["cy"] = alx::variant(cy);
            out["radius"] = alx::variant(r);
            out["rms"] = alx::variant(rms);
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_intersect_line_circle(fwrap& _fw) {
        guard("intersect_line_circle", [&] {
            Line2D l = parse_line_2d(req(_fw, 0, "intersect_line_circle", "line"), "intersect_line_circle", "line");
            Circle2D c =
                parse_circle_2d(req(_fw, 1, "intersect_line_circle", "circle"), "intersect_line_circle", "circle");
            double fx = l.x0 - c.cx;
            double fy = l.y0 - c.cy;
            double b = fx * l.dx + fy * l.dy;
            double disc = b * b - (fx * fx + fy * fy - c.r * c.r);
            alx::varvec out;
            if (disc >= -1e-9) {
                if (disc < 1e-9) {
                    double t = -b;
                    alx::varvec xy;
                    xy.push_back(alx::variant(l.x0 + t * l.dx));
                    xy.push_back(alx::variant(l.y0 + t * l.dy));
                    out.push_back(alx::variant(std::move(xy)));
                } else {
                    double s = std::sqrt(disc);
                    for (double t : {-b - s, -b + s}) {
                        alx::varvec xy;
                        xy.push_back(alx::variant(l.x0 + t * l.dx));
                        xy.push_back(alx::variant(l.y0 + t * l.dy));
                        out.push_back(alx::variant(std::move(xy)));
                    }
                }
            }
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_intersect_circles(fwrap& _fw) {
        guard("intersect_circles", [&] {
            Circle2D c1 = parse_circle_2d(req(_fw, 0, "intersect_circles", "c1"), "intersect_circles", "c1");
            Circle2D c2 = parse_circle_2d(req(_fw, 1, "intersect_circles", "c2"), "intersect_circles", "c2");
            double dx = c2.cx - c1.cx;
            double dy = c2.cy - c1.cy;
            double d = std::hypot(dx, dy);
            alx::varvec out;
            if (d >= 1e-9 && d <= c1.r + c2.r + 1e-9 && d >= std::fabs(c1.r - c2.r) - 1e-9) {
                double a = (c1.r * c1.r - c2.r * c2.r + d * d) / (2.0 * d);
                double h2 = c1.r * c1.r - a * a;
                double px = c1.cx + a * dx / d;
                double py = c1.cy + a * dy / d;
                if (h2 <= 1e-9) {
                    alx::varvec xy;
                    xy.push_back(alx::variant(px));
                    xy.push_back(alx::variant(py));
                    out.push_back(alx::variant(std::move(xy)));
                } else {
                    double h = std::sqrt(h2);
                    double rx = -dy * (h / d);
                    double ry = dx * (h / d);
                    alx::varvec p1;
                    p1.push_back(alx::variant(px + rx));
                    p1.push_back(alx::variant(py + ry));
                    alx::varvec p2;
                    p2.push_back(alx::variant(px - rx));
                    p2.push_back(alx::variant(py - ry));
                    out.push_back(alx::variant(std::move(p1)));
                    out.push_back(alx::variant(std::move(p2)));
                }
            }
            _fw.freturn(alx::variant(std::move(out)));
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
        _fw.bind("min_enclosing_triangle", fn_min_enclosing_triangle, "shape");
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
        _fw.bind("is_contour_convex", fn_is_contour_convex, "shape");
        _fw.bind("rotated_rect_intersection", fn_rotated_rect_intersection, "shape");
        _fw.bind("clip_line", fn_clip_line, "shape");
        _fw.bind("point_dist", fn_point_dist, "shape");
        _fw.bind("point_seg_dist", fn_point_seg_dist, "shape");
        _fw.bind("project_point_line", fn_project_point_line, "shape");
        _fw.bind("intersect_segments", fn_intersect_segments, "shape");
        _fw.bind("fit_circle", fn_fit_circle, "shape");
        _fw.bind("intersect_line_circle", fn_intersect_line_circle, "shape");
        _fw.bind("intersect_circles", fn_intersect_circles, "shape");
    }

} // namespace axc_cv
