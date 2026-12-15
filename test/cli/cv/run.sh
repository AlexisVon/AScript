#!/bin/bash
# cv link tests — require -DBUILD_LINKS=ON and the package in lib/opencv
set -u

ROOT=$(realpath "$(dirname "$0")/../../..")
CLI="$ROOT/bin/axc-cli"
LINK_DIR="$ROOT/bin/links"

[ -x "$CLI" ] || { echo "missing $CLI"; exit 1; }
[ -f "$LINK_DIR/cv.so" ] || { echo "missing $LINK_DIR/cv.so (configure with -DBUILD_LINKS=ON)"; exit 1; }
export LD_LIBRARY_PATH="$ROOT/bin:$ROOT/bin/alxlib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

failed=0
check() {
    if grep -q "$2" <<< "$out"; then
        echo "PASS $1"
    else
        echo "FAIL $1 (missing '$2')"
        failed=1
    fi
}

if ! out=$("$CLI" -p "$LINK_DIR" "$ROOT/test/cli/cv/smoke.axc" 2>&1); then
    echo "$out"
    echo "FAIL smoke exit"
    exit 1
fi
check version "version: 4.14.0"
check created "created: 64x48 8uc3"
check png "png bytes:"
check decoded "decoded: 64x48 8uc3"
check gray "gray: 8uc1"
check resize "resized: 32x24"
check split "split: 3"
check merge10 "merge10: 8uc10 ch=10"
check convert10 "convert10: 16uc10"
check sobel "sobel: 16sc1"
check rotate "rot: 48x64"
check crop "crop: 16x16"
check file "file: 64x48"
check filters "filters ok"
check arith "arith ok"
check xform "xform: 20x40 pending=true"
check commit1 "commit1: 20x40 pending=false"
check trace "trace: 40x80 fwd=39.0,1.0 inv=20.0,20.0"
check apply "apply: 40x80 mat=9"
check oob "oob: inv=true fwd=true"
check arb_rot "arb_rot: 64x48"
check px1 "px1: 200"
check px3 "px3: 10,20,30"
check pxf "pxf: 1.5"
check blobs "blobs: count=2 has_lbl=false lbl=32sc1 area0="
check contours "contours: n=2 h=2"
check min_area_rect "min_area_rect: pts=4"
check poly_draw "poly_draw: px=255"
check in_range "in_range: p1=255,0 p3=255,0"
check adaptive_thr "adaptive_thr: 8uc1 8uc1"
check fit_line "fit_line: ok=true"
check approx_poly "approx_poly: n=4"
check min_circle "min_circle: c=5.0,5.0 r=7.0"
check min_triangle "min_triangle: n=3 area=50.0"
check fit_ellipse "fit_ellipse: c=20.0,20.0 sz=20.0x20.0"
check match_template "match_template: pos=10,8 hm=32fc1 sq=10,8 has_hm=false"
check clahe "clahe: 8uc1 8uc1 16uc1"
check warp_perspective "warp_perspective: 40x30"
check xform_persp "xform_persp: 80x60 app=80x60 px=255,255 inv=10.0,10.0"
check xform_persp_chain "xform_persp_chain: px=255,255 oob=true"

if ! out=$("$CLI" -p "$LINK_DIR" "$ROOT/test/cli/cv/errors.axc" 2>&1); then
    echo "$out"
    echo "FAIL errors exit"
    exit 1
fi
check imread "imread: RuntimeError"
check info "info: TypeError"
check crop_err "crop: ArgError"
check merge "merge: ArgError"
check resize_err "resize: ArgError"
check cvt "cvt_color: ArgError"
check threshold "threshold: ArgError"
check imencode "imencode: RuntimeError"
check convert_err "convert: ArgError"
check blur_vec "blur_vec: ArgError"
check gblur_even "gblur_even: ArgError"
check gblur_zero "gblur_zero: ArgError"
check erode_iter "erode_iter: ArgError"
check erode_shape "erode_shape: ArgError"
check dilate_custom_shape "dilate_custom_shape: ArgError"
check get_pixel_oob "get_pixel_oob: ArgError"
check set_pixel_cn "set_pixel_cn: ArgError"
check map_point_type "map_point_type: TypeError"
check xform_static_area "xform_static_area: ArgError"
check xform_top_fn "xform_top_fn: ArgError"
check xform_dup "xform_dup: ArgError"
check blobs_cn "blobs_cn: ArgError"
check blobs_conn "blobs_conn: ArgError"
check contours_mode "contours_mode: ArgError"
check min_area_rect_pts "min_area_rect_pts: ArgError"
check polylines_empty "polylines_empty: ArgError"
check polylines_thick "polylines_thick: ArgError"
check fill_poly_pts "fill_poly_pts: ArgError"
check in_range_cn "in_range_cn: ArgError"
check athr_cn "athr_cn: ArgError"
check athr_even "athr_even: ArgError"
check athr_method "athr_method: ArgError"
check fit_line_pts "fit_line_pts: ArgError"
check fit_line_dist "fit_line_dist: ArgError"
check approx_neg_eps "approx_neg_eps: ArgError"
check min_circle_empty "min_circle_empty: ArgError"
check min_triangle_pts "min_triangle_pts: ArgError"
check fit_ellipse_pts "fit_ellipse_pts: ArgError"
check match_size "match_size: ArgError"
check match_type "match_type: ArgError"
check match_method "match_method: ArgError"
check clahe_cn "clahe_cn: ArgError"
check clahe_clip "clahe_clip: ArgError"
check clahe_grid "clahe_grid: ArgError"
check persp_3pts "persp_3pts: ArgError"
check persp_collinear "persp_collinear: ArgError"
check persp_5pts "persp_5pts: ArgError"
check fit_line_neg_param "fit_line_neg_param: ArgError"
check athr_b1 "athr_b1: ArgError"
check athr_type "athr_type: ArgError"
check match_depth "match_depth: ArgError"
check in_range_5ch "in_range_5ch: ArgError"
check clahe_grid_type "clahe_grid_type: TypeError"
check xform_stat_area "xform_stat_area: ArgError"
check mml_cn "mml_cn: ArgError"
check cnz_cn "cnz_cn: ArgError"
check fnz_cn "fnz_cn: ArgError"
check mean_std_mask_sz "mean_std_mask_sz: ArgError"
check cmp_hist_len "cmp_hist_len: ArgError"
check reduce_dim "reduce_dim: ArgError"
check peaks_dist "peaks_dist: ArgError"
check mag_depth "mag_depth: ArgError"
check cmp_op "cmp_op: ArgError"
check carea_pts "carea_pts: ArgError"
check blobs_area_range "blobs_area_range: ArgError"
check sobel_scharr_order "sobel_scharr_order: ArgError"
check rotate_border "rotate_border: ArgError"
check xform_feat_area "xform_feat_area: ArgError"
check affine_collinear "affine_collinear: ArgError"
check hough_alt_p2 "hough_alt_p2: ArgError"
check lut_len "lut_len: ArgError"
check pyr_border "pyr_border: ArgError"
check ws_markers "ws_markers: ArgError"
check pc_size "pc_size: ArgError"
check xform_calib_area "xform_calib_area: ArgError"
check xform_code_area "xform_code_area: ArgError"
check nlm_even_win "nlm_even_win: ArgError"
check aruco_id_oob "aruco_id_oob: ArgError"
check rod_len "rod_len: ArgError"

if ! out=$("$CLI" -p "$LINK_DIR" "$ROOT/test/cli/cv/p0.axc" 2>&1); then
    echo "$out"
    echo "FAIL p0 exit"
    exit 1
fi
check stat_mean_std "stat_mean_std: ok"
check stat_min_max_loc "stat_min_max_loc: ok"
check stat_nonzero "stat_nonzero: ok"
check stat_hist "stat_hist: ok"
check stat_reduce "stat_reduce: ok"
check stat_find_peaks "stat_find_peaks: ok"
check arith_and_blobs_loop "arith_and_blobs_loop: ok"
check shape_and_draw_contours "shape_and_draw_contours: ok"
check compat_enhancements "compat_enhancements: ok"

if ! out=$("$CLI" -p "$LINK_DIR" "$ROOT/test/cli/cv/a_tail.axc" 2>&1); then
    echo "$out"
    echo "FAIL a_tail exit"
    exit 1
fi
check shape_a "shape_a: ok"
check morph_a "morph_a: ok"
check geom_a "geom_a: ok"
check feat_a "feat_a: ok"
check filter_a "filter_a: ok"
check color_a "color_a: ok"

if ! out=$("$CLI" -p "$LINK_DIR" "$ROOT/test/cli/cv/b_class.axc" 2>&1); then
    echo "$out"
    echo "FAIL b_class exit"
    exit 1
fi
check photo_b "photo_b: ok"
check feat_b "feat_b: ok"
check calib_b "calib_b: ok"
check code_b "code_b: ok"

if ! out=$("$CLI" -p "$LINK_DIR" "$ROOT/test/cli/cv/ext_ops.axc" 2>&1); then
    echo "$out"
    echo "FAIL ext_ops exit"
    exit 1
fi
check ext_geom "ext_geom: ok"
check ext_color "ext_color: ok"
check ext_draw "ext_draw: ok"
check ext_arith "ext_arith: ok"
check ext_filter_morph "ext_filter_morph: ok"
check ext_stat "ext_stat: ok"
check ext_shape_geom "ext_shape_geom: ok"

if [ "$failed" -eq 0 ]; then
    echo "cv tests passed"
fi
exit "$failed"
