#include "cv_util.h"

#include <opencv2/objdetect.hpp>
#include <opencv2/objdetect/aruco_detector.hpp>
#include <opencv2/objdetect/barcode.hpp>

#include <cstring>
#include <string>
#include <vector>

namespace {

    using namespace axc_cv;

    int aruco_dict_of(const char* _s, const char* _fn) {
        if (std::strcmp(_s, "4x4_50") == 0) return cv::aruco::DICT_4X4_50;
        if (std::strcmp(_s, "4x4_100") == 0) return cv::aruco::DICT_4X4_100;
        if (std::strcmp(_s, "4x4_250") == 0) return cv::aruco::DICT_4X4_250;
        if (std::strcmp(_s, "4x4_1000") == 0) return cv::aruco::DICT_4X4_1000;
        if (std::strcmp(_s, "5x5_50") == 0) return cv::aruco::DICT_5X5_50;
        if (std::strcmp(_s, "5x5_100") == 0) return cv::aruco::DICT_5X5_100;
        if (std::strcmp(_s, "5x5_250") == 0) return cv::aruco::DICT_5X5_250;
        if (std::strcmp(_s, "5x5_1000") == 0) return cv::aruco::DICT_5X5_1000;
        if (std::strcmp(_s, "6x6_50") == 0) return cv::aruco::DICT_6X6_50;
        if (std::strcmp(_s, "6x6_100") == 0) return cv::aruco::DICT_6X6_100;
        if (std::strcmp(_s, "6x6_250") == 0) return cv::aruco::DICT_6X6_250;
        if (std::strcmp(_s, "6x6_1000") == 0) return cv::aruco::DICT_6X6_1000;
        if (std::strcmp(_s, "7x7_50") == 0) return cv::aruco::DICT_7X7_50;
        if (std::strcmp(_s, "7x7_100") == 0) return cv::aruco::DICT_7X7_100;
        if (std::strcmp(_s, "7x7_250") == 0) return cv::aruco::DICT_7X7_250;
        if (std::strcmp(_s, "7x7_1000") == 0) return cv::aruco::DICT_7X7_1000;
        if (std::strcmp(_s, "apriltag_16h5") == 0) return cv::aruco::DICT_APRILTAG_16h5;
        if (std::strcmp(_s, "apriltag_25h9") == 0) return cv::aruco::DICT_APRILTAG_25h9;
        if (std::strcmp(_s, "apriltag_36h10") == 0) return cv::aruco::DICT_APRILTAG_36h10;
        if (std::strcmp(_s, "apriltag_36h11") == 0) return cv::aruco::DICT_APRILTAG_36h11;
        fail(_fn, std::string("unknown aruco dictionary '") + _s + "'", error_type::ArgError);
    }

    alx::varvec pack_quad(const cv::Mat& _pts, int _idx) {
        alx::varvec quad;
        quad.reserve(4);
        if (_pts.empty()) return quad;
        cv::Mat fpts;
        if (_pts.channels() == 2) {
            if (_pts.depth() == CV_32F)
                fpts = _pts;
            else
                _pts.convertTo(fpts, CV_32FC2);
        } else if (_pts.channels() == 1 && _pts.cols == 2) {
            cv::Mat tmp;
            _pts.convertTo(tmp, CV_32F);
            fpts = tmp.reshape(2, 0);
        } else {
            return quad;
        }
        cv::Mat cont = fpts.isContinuous() ? fpts : fpts.clone();
        size_t total_pts = cont.total();
        size_t base = static_cast<size_t>(_idx) * 4;
        if (base + 4 > total_pts) return quad;
        const cv::Point2f* ptr = cont.ptr<cv::Point2f>(0) + base;
        for (int c = 0; c < 4; c++) {
            alx::varvec pt;
            pt.reserve(2);
            pt.push_back(alx::variant(static_cast<double>(ptr[c].x)));
            pt.push_back(alx::variant(static_cast<double>(ptr[c].y)));
            quad.push_back(alx::variant(std::move(pt)));
        }
        return quad;
    }

    void fn_qr_detect(fwrap& _fw) {
        guard("qr_detect", [&] {
            cv::Mat* m = image(_fw, 0, "qr_detect", "img");
            if (m->depth() != CV_8U || (m->channels() != 1 && m->channels() != 3))
                fail("qr_detect", "'img' must be 8u 1- or 3-channel", error_type::ArgError);
            cv::QRCodeDetector det;
            std::vector<std::string> decoded;
            cv::Mat points;
            det.detectAndDecodeMulti(*m, decoded, points);
            alx::varvec out;
            out.reserve(decoded.size());
            for (size_t i = 0; i < decoded.size(); i++) {
                alx::varmap item;
                item["text"] = alx::variant(decoded[i]);
                item["points"] = alx::variant(pack_quad(points, static_cast<int>(i)));
                out.push_back(alx::variant(std::move(item)));
            }
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_barcode_detect(fwrap& _fw) {
        guard("barcode_detect", [&] {
            cv::Mat* m = image(_fw, 0, "barcode_detect", "img");
            if (m->depth() != CV_8U || (m->channels() != 1 && m->channels() != 3))
                fail("barcode_detect", "'img' must be 8u 1- or 3-channel", error_type::ArgError);
            cv::barcode::BarcodeDetector det;
            std::vector<std::string> decoded;
            std::vector<std::string> types;
            cv::Mat points;
            det.detectAndDecodeWithType(*m, decoded, types, points);
            alx::varvec out;
            out.reserve(decoded.size());
            for (size_t i = 0; i < decoded.size(); i++) {
                alx::varmap item;
                item["text"] = alx::variant(decoded[i]);
                item["type"] = alx::variant(i < types.size() ? types[i] : std::string());
                item["points"] = alx::variant(pack_quad(points, static_cast<int>(i)));
                out.push_back(alx::variant(std::move(item)));
            }
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_aruco_detect(fwrap& _fw) {
        guard("aruco_detect", [&] {
            cv::Mat* m = image(_fw, 0, "aruco_detect", "img");
            if (m->depth() != CV_8U || (m->channels() != 1 && m->channels() != 3))
                fail("aruco_detect", "'img' must be 8u 1- or 3-channel", error_type::ArgError);
            int dict_id = aruco_dict_of(text_or(_fw, 1, "aruco_detect", "dict", "4x4_50"), "aruco_detect");
            double bit_thr = number_or(_fw, 2, "aruco_detect", "valid_bit_thr", -1.0);
            if (!std::isfinite(bit_thr) || bit_thr > 1.0)
                fail("aruco_detect", "'valid_bit_thr' must be in [0, 1] or negative", error_type::ArgError);

            cv::aruco::Dictionary dict = cv::aruco::getPredefinedDictionary(dict_id);
            cv::aruco::DetectorParameters params;
            if (bit_thr >= 0.0) params.validBitIdThreshold = static_cast<float>(bit_thr);
            cv::aruco::ArucoDetector det(dict, params);
            std::vector<std::vector<cv::Point2f>> corners;
            std::vector<int> ids;
            det.detectMarkers(*m, corners, ids);

            alx::varvec out;
            out.reserve(ids.size());
            for (size_t i = 0; i < ids.size(); i++) {
                alx::varvec quad;
                quad.reserve(corners[i].size());
                for (const cv::Point2f& p : corners[i]) {
                    alx::varvec pt;
                    pt.reserve(2);
                    pt.push_back(alx::variant(static_cast<double>(p.x)));
                    pt.push_back(alx::variant(static_cast<double>(p.y)));
                    quad.push_back(alx::variant(std::move(pt)));
                }
                alx::varmap item;
                item["id"] = alx::variant(static_cast<alx::int_64>(ids[i]));
                item["corners"] = alx::variant(std::move(quad));
                out.push_back(alx::variant(std::move(item)));
            }
            _fw.freturn(alx::variant(std::move(out)));
        });
    }

    void fn_aruco_generate(fwrap& _fw) {
        guard("aruco_generate", [&] {
            std::int64_t id = integer(_fw, 0, "aruco_generate", "id");
            int size = positive_int(_fw, 1, "aruco_generate", "size");
            int dict_id = aruco_dict_of(text_or(_fw, 2, "aruco_generate", "dict", "4x4_50"), "aruco_generate");
            int border = positive_int_or(_fw, 3, "aruco_generate", "border_bits", 1);
            cv::aruco::Dictionary dict = cv::aruco::getPredefinedDictionary(dict_id);
            if (id < 0 || id >= dict.bytesList.rows)
                fail("aruco_generate", "'id' out of range for dictionary", error_type::ArgError);
            cv::Mat out;
            cv::aruco::generateImageMarker(dict, static_cast<int>(id), size, out, border);
            _fw.freturn(wrap(std::move(out)));
        });
    }

} // namespace

namespace axc_cv {

    void register_code(fwrap& _fw) {
        _fw.bind("qr_detect", fn_qr_detect, "code");
        _fw.bind("barcode_detect", fn_barcode_detect, "code");
        _fw.bind("aruco_detect", fn_aruco_detect, "code");
        _fw.bind("aruco_generate", fn_aruco_generate, "code");
    }

} // namespace axc_cv
