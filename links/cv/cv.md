# cv Link

```ascript
link "bin/links/cv.so" as cv;
```

补全元数据在 `cv.json`（与 `cv.so` 同目录），GUI 按 `link ... as alias` 的别名提示 `alias.`。

OpenCV 4.14.0 静态编入 `cv.so`。图像是 `cv::Mat` 的不透明句柄；脚本变量之间的句柄拷贝共享同一块像素，绘制类函数原地修改，对副本同样可见。所有失败（读不到文件、句柄类型不符、空图、OpenCV 断言）一律抛异常，不返回 null。

- 颜色参数统一为 `0xRRGGBB`，内部转 BGR；单通道图像按亮度取值。
- 类型串：`8u`、`8s`、`16u`、`16s`、`32s`、`32f`、`64f`，可带 `cN`（如 `c3`、`c10`）。
- 边界模式 `border`：`constant`（默认）| `replicate` | `reflect` | `reflect101` | `wrap`。
- 纯算子返回新句柄；`cv.draw.*`（`line` / `rect` / `circle` / `ellipse` / `text` / `polylines` / `fill_poly` / `contours`）原地修改并返回同一句柄。
- 同一个 Mat 被多个脚本线程并发写由调用方负责，库不加锁（OpenCV 语义）。

## IO

### `cv.imread(path, [mode="color"]) → handle`
`mode`：`color` | `gray` | `unchanged`。

### `cv.imwrite(path, img, [params]) → bool`
`params` 可选 map：`jpeg_quality`、`png_compression`、`webp_quality`、`tiff_compression`。

### `cv.imdecode(data, [mode="color"]) → handle`
### `cv.imencode(img, ext, [params]) → bytes`
`ext` 可写 `"png"` 或 `".png"`，支持 OpenCV 自带的 PNG/JPEG/WebP/TIFF/BMP 编码器。
### `cv.create(width, height, type, [color]) → handle`
### `cv.clone(img) → handle`
### `cv.get_pixel(img, x, y) → number | vec`
读取 `(x, y)` 像素值：单通道返回标量（整型深度返回 int，浮点返回 float），多通道按 Mat 原始通道顺序返回 `vec`。
### `cv.set_pixel(img, x, y, value) → handle`
原地写入 `(x, y)` 像素值（按深度饱和截断），返回同一句柄；单通道传标量，多通道传长度等于通道数的 `vec`。
### `cv.info(handle) → map`
- 对 `cv::Mat` 返回 `{width, height, channels, depth, mat_type}`（`type` 是语言内置函数名，不能作字段名）。
- 对 `cv::Trace` 返回 `{width, height, origin_width, origin_height, matrix}`。
### `cv.version() → string`

## 几何（`cv.geom`）

### `cv.geom.resize(img, width, height, [interp="linear"]) → handle`
`interp`：`nearest` | `linear` | `cubic` | `area` | `lanczos`。
### `cv.geom.crop(img, x, y, width, height) → handle`
裁剪并复制，不共享原图。
### `cv.geom.rotate(img, angle, [fill=0], [interp="linear"], [border="constant"]) → handle`
顺时针旋转 `angle` 度；`0` / `90` / `180` / `270`（及等价负值）走无损正交快路径，其他任意角度围绕中心旋转并以 `border`（`constant` 时使用 `fill`）填充空白区域。
### `cv.geom.flip(img, axis) → handle`
`axis`：`"x"`（上下翻转）| `"y"`（左右翻转）| `"both"`，也接受 `0` / `1` / `-1`。
### `cv.geom.transpose(img) → handle`
### `cv.geom.warp_perspective(img, src_pts, dst_pts, width, height, [fill=0], [interp="linear"], [border="constant"]) → handle`
四点透视变换（`src_pts` / `dst_pts` 各为 4 个 `[x, y]` 点），也支持直接传入 9 元素或 3×3 单应矩阵：`warp_perspective(img, H, width, height, [fill=0], [interp="linear"], [border="constant"])`；空白区按 `border`（`constant` 时以 `fill`）填充。
### `cv.geom.get_affine_transform(src_pts, dst_pts) → vec`
由 3 组对应点计算 2×3 仿射矩阵，返回 6 元素向量 `[a, b, tx, c, d, ty]`。
### `cv.geom.warp_affine(img, matrix, width, height, [fill=0], [interp="linear"], [border="constant"]) → handle`
2×3 仿射变换，`matrix` 支持 6 元素扁平 `vec` 或 `2×3` 嵌套 `vec`。
### `cv.geom.remap(img, map_x, map_y, [interp="linear"], [border="constant"], [fill=0]) → handle`
按 `32f` 单通道坐标映射表 `map_x` / `map_y`（同尺寸）对图像重采样。
### `cv.geom.warp_polar(img, cx, cy, max_radius, [width=0], [height=0], [mode="linear"], [inverse=false], [interp="linear"]) → handle`
以 `(cx, cy)` 为中心做极坐标/对数极坐标展开（`mode`：`linear` | `log`，`inverse=true` 为逆映射）。
### `cv.geom.copy_make_border(img, top, bottom, left, right, [border="constant"], [fill=0]) → handle`
四周边界扩展填充。
### `cv.geom.hconcat(images) → handle`
### `cv.geom.vconcat(images) → handle`
水平 / 垂直拼接图像列表（同高度或同宽度且同类型）。
### `cv.geom.paste(dst, src, x, y, [mask=null]) → handle`
纯函数：克隆 `dst` 并将 `src` 贴到 `(x, y)` 处（可选同尺寸 `8uc1` 掩膜）。
### `cv.geom.get_perspective_transform(src_pts, dst_pts) → vec`
由 4 组对应点计算 3×3 单应矩阵，返回 9 元素 `vec`。
### `cv.geom.transform_points(points, matrix) → vec`
使用 2×3 仿射矩阵（6 元素或 2×3 `vec`）批量变换 2D 点集 `[[x, y], ...]`。
### `cv.geom.perspective_transform(points, H) → vec`
使用 3×3 单应矩阵（9 元素或 3×3 `vec`）批量变换 2D 点集 `[[x, y], ...]`。

## 连续变换区（area）与坐标溯源

### `cv.xform(key, img) → bool`
创建命名变换区 `cv.<key>`，用语言关键字 `remove cv.<key>;` 释放。若 `key` 与已有静态区域（如 `draw`、`geom`）、顶层函数或已有变换区重名则抛 `ArgError`；复用已有变换区请调用 `cv.<key>.reset(new_img)`，销毁后重建请先 `remove cv.<key>;`。区域内复用几何算子（省去 `img` 参数）叠加 3×3 变换矩阵，单步走 OpenCV 快路径、多步合并为单次 `warpAffine` 或 `warpPerspective`：

- `cv.<key>.crop(x, y, width, height)` / `resize(width, height, [interp])` / `rotate(angle, [fill], [interp])` / `flip(axis)` / `transpose()` / `affine(matrix, width, height, [fill], [interp])` / `perspective(src_pts, dst_pts | H, width, height, [fill], [interp])`
- `cv.<key>.commit() → handle`：结算当前待执行变换并返回独立 `cv::Mat`；`cv.<key>` 可继续追加变换并再次 `commit`。
- `cv.<key>.trace() → trace`：导出不含像素的轻量溯源句柄 `cv::Trace`（含 3×3 矩阵与每步裁切/旋转/透视有效域约束），`remove cv.<key>;` 后仍可长期溯源。
- `cv.<key>.apply(img) → handle`：将当前累积变换应用到另一张图，不改变 `cv.<key>` 状态。
- `cv.<key>.reset([img])`：传入新图时重置整个变换区，不传参时以当前状态为新坐标原点。
- `cv.<key>.map_point(x, y)` / `inv_map_point(x, y)` / `info()`：直接查询当前变换区坐标映射与状态。

### `cv.map_point(trace, x, y) → vec | null`
将最初源图坐标 `(x, y)` 映射到结果图 `[x', y']`；若落出有效域（含中间裁切/旋转/透视边界）则返回 `null`。
### `cv.inv_map_point(trace, x, y) → vec | null`
将结果图坐标 `(x, y)` 反向映射回最初源图 `[x0, y0]`；若落出源图或中间有效域（如 `crop → rotate` 产生的填充边）则返回 `null`。

## 色彩与阈值（`cv.color`）

### `cv.color.cvt_color(img, code) → handle`
`code`：`bgr2gray`、`rgb2gray`、`gray2bgr`、`gray2rgb`、`bgr2rgb`、`rgb2bgr`、`bgra2bgr`、`bgr2bgra`、`bgr2hsv`、`hsv2bgr`、`bgr2hls`、`hls2bgr`、`bgr2yuv`、`yuv2bgr`、`bgr2lab`、`lab2bgr`、`bgr2luv`、`luv2bgr`。
### `cv.color.threshold(img, thresh, maxval, [type="binary"], [with_thresh=false]) → handle | map`
`type`：`binary`、`binary_inv`、`trunc`、`tozero`、`tozero_inv`、`otsu`、`otsu_inv`、`triangle`、`triangle_inv`。`with_thresh=true` 时返回 `{image, thresh}`，便于读取 Otsu/Triangle 计算出的实际阈值。
### `cv.color.split(img) → vec<handle>`
### `cv.color.merge(images) → handle`
### `cv.color.convert(img, type, [scale=1], [offset=0]) → handle`
只改深度；`type` 的通道数必须与输入一致（要改通道用 `cv.color.cvt_color` 或 `cv.color.split`/`cv.color.merge`）。
### `cv.color.in_range(img, lower, upper) → handle`
按通道闭区间阈值分割，输出 `8u` 单通道掩膜（0/255）；单通道接受标量，多通道接受长度等于通道数的 `vec`。
### `cv.color.adaptive_threshold(img, maxval, block_size, c, [method="gaussian"], [type="binary"]) → handle`
局部自适应阈值（输入 `8u` 单通道，`block_size` 为 ≥ 3 的奇数）；`method`：`mean` | `gaussian`；`type`：`binary` | `binary_inv`。
### `cv.color.clahe(img, [clip_limit=2.0], [tile_grid=8]) → handle`
限制对比度自适应直方图均衡（输入 `8u` 或 `16u` 单通道，`tile_grid` 支持 `k` 或 `[kx, ky]`）。
### `cv.color.lut(img, table) → handle`
对 `8u` 图像查表映射；`table` 支持长度 256 的数值 `vec` 或 256 元素 `8u` Mat（1 通道或与图像同通道）。
### `cv.color.equalize_hist(img) → handle`
对 `8u` 单通道图像做全局直方图均衡化。
### `cv.color.apply_colormap(img, [colormap="turbo"]) → handle`
将 `8u` 1 或 3 通道图像映射为伪彩 `8uc3`；`colormap`：`turbo` | `jet` | `viridis` | `inferno` | `plasma` | `magma` | `hot` | `cool` | `rainbow` | `bone` | `ocean` | `hsv` | `parula` | `twilight`。

## 滤波（`cv.filter`）

### `cv.filter.blur(img, ksize) → handle`
`ksize` 可为正整数 `k` 或 `[kw, kh]`。
### `cv.filter.gaussian_blur(img, ksize, [sigma=0]) → handle`
`ksize` 可为 `k` 或 `[kw, kh]`（各自为正奇数或 0）；`sigma` 可为单值或 `[sigmaX, sigmaY]`；某维度 `ksize` 为 0 时对应方向必须有正 `sigma`。
### `cv.filter.median_blur(img, ksize) → handle`
`ksize` 为奇数且 ≥ 3。
### `cv.filter.bilateral(img, d, sigma_color, sigma_space) → handle`
### `cv.filter.sobel(img, dx, dy, [ksize=3]) → handle`
输出 `16s`，`ksize` 支持 `1`/`3`/`5`/`7` 以及 `-1` 或 `"scharr"`（Scharr 核，要求 `dx + dy == 1`）；负梯度转 `8u` 请用 `cv.arith.convert_abs`。
### `cv.filter.laplacian(img, [ksize=1]) → handle`
输出 `16s`。
### `cv.filter.canny(img, low, high, [aperture=3], [l2_gradient=false]) → handle`
输入为 8 位单通道；`l2_gradient=true` 时使用更精确的 L2 梯度幅值。
### `cv.filter.filter2d(img, kernel, [ddepth=""], [delta=0], [border="reflect101"]) → handle`
自定义 2D 卷积，`kernel` 支持单通道 Mat 或二维数值 `vec`；`ddepth` 为空时保持源深度。
### `cv.filter.gabor_kernel(ksize, sigma, theta, lambd, [gamma=0.5], [psi=pi/2]) → handle`
生成 `32f` 单通道 Gabor 卷积核，可直接传给 `cv.filter.filter2d`。
### `cv.filter.pyr_down(img, [width=0], [height=0], [border="reflect101"]) → handle`
### `cv.filter.pyr_up(img, [width=0], [height=0], [border="reflect101"]) → handle`
高斯金字塔下采样/上采样（`border` 支持 `replicate` | `reflect` | `reflect101`）。
### `cv.filter.dft(img, [pad=false]) → handle`
2D 离散傅里叶变换，返回 2 通道复数谱（`32fc2` 或 `64fc2`）；`pad=true` 时自动零填充至最优 DFT 尺寸。
### `cv.filter.idft(spec, [real_only=true], [scale=true]) → handle`
2D 逆傅里叶变换，默认归一化并输出实部（`32fc1`/`64fc1`）。
### `cv.filter.inpaint(img, mask, [radius=3.0], [method="telea"]) → handle`
基于掩膜的图像修补（`img` 为 `8u` 1 或 3 通道，`mask` 为同尺寸 `8u` 单通道非零掩膜）；`method`：`telea` | `ns`。
### `cv.filter.denoise_nlm(img, [h=3.0], [h_color=h], [template_win=7], [search_win=21]) → handle`
非局部均值降噪（`8u` 1 或 3 通道，窗口尺寸须为奇数）。
### `cv.filter.dft_shift(img) → handle`
四象限频谱中心化交换（配合 `dft` / `idft` 使用）。
### `cv.filter.edge_preserving(img, [flags="recursive"], [sigma_s=60.0], [sigma_r=0.4]) → handle`
边缘保持平滑滤波（`8uc3`）；`flags`：`recursive` | `normconv`。
### `cv.filter.detail_enhance(img, [sigma_s=10.0], [sigma_r=0.15]) → handle`
细节增强滤波（`8uc3`）。
### `cv.filter.seamless_clone(src, dst, mask, cx, cy, [mode="normal"]) → handle`
泊松无缝融合（`src`/`dst` 为 `8uc3`，`mask` 为同 `src` 尺寸 `8uc1`）；`mode`：`normal` | `mixed` | `monochrome`。

## 形态学（`cv.morph`）

### `cv.morph.erode(img, ksize, [iterations=1], [shape="rect"]) → handle`
### `cv.morph.dilate(img, ksize, [iterations=1], [shape="rect"]) → handle`
### `cv.morph.morphology(img, op, ksize, [iterations=1], [shape="rect"], [border="constant"]) → handle`
`op`：`open`、`close`、`gradient`、`tophat`、`blackhat`、`hitmiss`（要求 `8u` 单通道）。`ksize` 可为正整数 `k`、`[kw, kh]` 或自定义核图像句柄（传自定义核时不可指定 `shape`）；`shape`：`rect` | `cross` | `ellipse`。
### `cv.morph.distance_transform(img, [dist="l2"], [mask_size=5]) → handle`
对 `8u` 单通道二值图计算到最近零像素的距离图（`32fc1`）；`dist`：`l2` | `l1` | `c`，`mask_size`：`0` | `3` | `5`。
### `cv.morph.watershed(img, markers) → handle`
基于标记的分水岭分割（`img` 为 `8u` 3 通道，`markers` 为同尺寸 `32s` 单通道），克隆 `markers` 后返回结果（边界像素为 `-1`）。
### `cv.morph.flood_fill(img, x, y, new_val, [lo_diff=0], [up_diff=0], [conn=4], [mask=null]) → map`
漫水填充（克隆原图后计算，支持 `8u`/`32f` 1 或 3 通道；`mask` 兼容 `(w, h)` 或 `(w+2, h+2)`），返回 `{img, area, rect: {x, y, w, h}}`。
### `cv.morph.grabcut(img, rect, [iterations=5]) → handle`
矩形框前景分割（`img` 为 `8uc3`，`rect` 兼容 `[x, y, w, h]` 或 `{x, y, width, height}`），返回 `8uc1` 前景掩膜（0/255）。

## 绘图（`cv.draw`，原地）

### `cv.draw.line(img, x1, y1, x2, y2, color, [thickness=1], [line_type=8]) → handle`
### `cv.draw.rect(img, x, y, width, height, color, [thickness=1], [line_type=8]) → handle`
`thickness < 0` 填充。
### `cv.draw.circle(img, cx, cy, radius, color, [thickness=1], [line_type=8]) → handle`
### `cv.draw.ellipse(img, cx, cy, ax, ay, angle, start, end, color, [thickness=1], [line_type=8]) → handle`
角度单位为度。
### `cv.draw.text(img, text, x, y, scale, color, [thickness=1], [font="simplex"], [line_type=8]) → handle`
`font`：`simplex`、`plain`、`duplex`、`complex`、`triplex`、`complex_small`、`script_simplex`、`script_complex`。Hershey 字体只支持 ASCII，非 ASCII 字符会显示为 `?`。
### `cv.draw.polylines(img, points, closed, color, [thickness=1], [line_type=8]) → handle`
绘制单条（`[[x, y], ...]`）或多条（`[[[x, y], ...], ...]`）折线，`thickness >= 1`。
### `cv.draw.fill_poly(img, points, color, [line_type=8]) → handle`
填充单个（`[[x, y], ...]`）或多个（`[[[x, y], ...], ...]`）多边形，常用于 ROI 掩膜生成。
### `cv.draw.contours(img, contours, index, color, [thickness=1], [line_type=8]) → handle`
绘制或填充（`thickness < 0`）轮廓列表 `[[[x, y], ...], ...]`；`index < 0` 绘制全部，否则绘制指定下标。
### `cv.draw.marker(img, x, y, color, [type="cross"], [size=20], [thickness=1], [line_type=8]) → handle`
绘制标记点；`type`：`cross` | `tilted_cross` | `star` | `diamond` | `square` | `triangle_up` | `triangle_down`。
### `cv.draw.arrowed_line(img, x1, y1, x2, y2, color, [thickness=1], [tip_length=0.1], [line_type=8]) → handle`
绘制带箭头的线段。
### `cv.draw.text_size(text, scale, [thickness=1], [font="simplex"]) → map`
计算文字绘制尺寸，返回 `{width, height, baseline}`。

## 形状与连通域（`cv.shape`）

### `cv.shape.blobs(img, [connectivity=8], [with_labels=false], [min_area=0], [max_area=0]) → map`
输入为 `8u` 单通道二值图（非零为前景），`connectivity` 为 `4` 或 `8`。`min_area`/`max_area` 为 `0` 表示不限，在 C++ 循环内直接过滤。返回 `{count, items}`，每项为 `{label, x, y, width, height, area, cx, cy}`（不含背景 0）；`with_labels=true` 时额外返回 `32s` 单通道 `labels` 图像句柄。
### `cv.shape.contours(img, [mode="external"], [method="simple"]) → map`
输入为 `8u` 单通道二值图（不修改原图）。`mode`：`external` | `list` | `ccomp` | `tree`；`method`：`simple` | `none` | `tc89_l1` | `tc89_kcos`。返回 `{contours: [[[x, y], ...], ...], hierarchy: [[next, prev, child, parent], ...]}`。
### `cv.shape.min_area_rect(points) → map`
求点集（至少 3 个 `[x, y]` 点）的最小外接旋转矩形，返回 `{cx, cy, width, height, angle, points}`（`points` 为 4 个角点）。
### `cv.shape.fit_line(points, [dist="l2"], [param=0], [reps=0.01], [aeps=0.01]) → map`
对点集（至少 2 个点）做直线拟合。`dist`：`l2` | `l1` | `l12` | `fair` | `welsch` | `huber`。返回 `{vx, vy, x0, y0, angle}`（单位方向向量、直线上一点及倾角，单位为度）。
### `cv.shape.approx_poly(points, epsilon, [closed=true]) → vec`
Douglas-Peucker 多边形逼近，返回简化后的点集 `[[x, y], ...]`。
### `cv.shape.min_enclosing_circle(points) → map`
求点集的最小外接圆，返回 `{cx, cy, radius}`。
### `cv.shape.min_enclosing_triangle(points) → map`
求点集（至少 3 个 `[x, y]` 点）的最小外接三角形，返回 `{area, points}`（`points` 为 3 个 `[x, y]` 顶点）。
### `cv.shape.fit_ellipse(points) → map`
对点集（至少 5 个点）做椭圆拟合，返回 `{cx, cy, width, height, angle}`。
### `cv.shape.match_template(img, templ, [method="ccoeff_normed"], [with_heatmap=false], [mask=null]) → map`
模板匹配（`img` 与 `templ` 同类型且为 `8u` 或 `32f`）。`method`：`sqdiff` | `sqdiff_normed` | `ccorr` | `ccorr_normed` | `ccoeff` | `ccoeff_normed`。`mask` 可选（与 `templ` 同尺寸）。返回 `{best_x, best_y, best_score, min_val, max_val, min_loc, max_loc}`（`sqdiff` 系列最佳取 `min`，其余取 `max`）；`with_heatmap=true` 时额外返回 `32f` 单通道响应图 `heatmap`。
### `cv.shape.contour_area(points, [oriented=false]) → float`
计算轮廓面积（至少 3 个点）；`oriented=true` 返回带符号面积。
### `cv.shape.arc_length(points, [closed=true]) → float`
计算曲线长度或闭合轮廓周长（至少 2 个点）。
### `cv.shape.bounding_rect(points) → map`
求点集的轴对齐外接矩形，返回 `{x, y, width, height}`。
### `cv.shape.convex_hull(points, [return_points=true], [clockwise=false]) → vec`
求点集（至少 3 个点）的凸包；`return_points=true` 返回 `[[x, y], ...]`，否则返回原始点下标列表。
### `cv.shape.convexity_defects(points) → vec<map>`
求轮廓（至少 4 个点）的凸缺陷，返回 `[{start_idx, end_idx, far_idx, start, end, far, depth}, ...]`（`depth` 为像素深度）。
### `cv.shape.moments(src, [binary=false]) → map`
支持单通道图像或轮廓点集，返回空间矩（`m00`–`m03`）、中心矩（`mu20`–`mu03`）、归一化中心矩（`nu20`–`nu03`）、质心 `cx`/`cy` 及 7 维 `hu` 矩数组。
### `cv.shape.point_polygon_test(points, pt, [measure_dist=false]) → float`
判断点 `pt`（`[x, y]`）与轮廓位置关系（内部 >0、边界 =0、外部 <0）；`measure_dist=true` 返回带符号最短欧氏距离。
### `cv.shape.hough_lines(img, [rho=1.0], [theta=pi/180], [threshold=100], [srn=0], [stn=0], [min_theta=0], [max_theta=pi]) → vec<map>`
标准霍夫直线检测（`8u` 单通道），返回 `[{rho, theta}, ...]`。
### `cv.shape.hough_lines_p(img, [rho=1.0], [theta=pi/180], [threshold=50], [min_len=0], [max_gap=0]) → vec<map>`
概率霍夫线段检测（`8u` 单通道），返回 `[{x1, y1, x2, y2}, ...]`。
### `cv.shape.hough_circles(img, [method="gradient"], [dp=1.0], [min_dist=20], [param1=100], [param2=30], [min_r=0], [max_r=0]) → vec<map>`
霍夫圆检测（`8u` 单通道）；`method`：`gradient` | `gradient_alt`（`gradient_alt` 默认 `dp=1.5, param2=0.85`），返回 `[{x, y, r}, ...]`。
### `cv.shape.detect_lines_lsd(img, [refine="std"]) → vec<map>`
LSD 亚像素线段检测（`8u` 单通道）；`refine`：`std` | `adv` | `none`，返回 `[{x1, y1, x2, y2, width}, ...]`。
### `cv.shape.match_shapes(points1, points2, [method="i1"]) → float`
基于 Hu 矩的轮廓形状比对（`method`：`i1` | `i2` | `i3`，值越小越相似）。
### `cv.shape.intersect_lines(line1, line2) → map`
求两条 2D 直线的交点与锐角夹角（度），返回 `{ok, x, y, angle}`；`line` 兼容 `{vx, vy, x0, y0}`、`{x1, y1, x2, y2}` 或 `[vx, vy, x0, y0]`。
### `cv.shape.point_line_dist(pt, line) → float`
计算点 `[x, y]` 到 2D 直线的垂直距离（`line` 格式同上）。
### `cv.shape.is_contour_convex(points) → bool`
判断轮廓（至少 3 个点）是否为凸多边形。
### `cv.shape.rotated_rect_intersection(rect1, rect2) → map`
求两个旋转矩形（`{cx, cy, width, height, angle}`）的交集，返回 `{kind: "none"|"partial"|"full", area, iou, points}`。
### `cv.shape.clip_line(width, height, line) → map`
将无限直线裁切到 `[0, width-1] × [0, height-1]` 图像矩形内，返回 `{ok, x1, y1, x2, y2}`。
### `cv.shape.point_dist(p1, p2) → float`
计算两 2D 点之间的欧氏距离。
### `cv.shape.point_seg_dist(pt, seg) → map`
计算点到有限线段（`{x1, y1, x2, y2}`、`[[x1, y1], [x2, y2]]` 或 `[x1, y1, x2, y2]`）的最短距离与最近点，返回 `{dist, x, y, t}`（`t ∈ [0, 1]`）。
### `cv.shape.project_point_line(pt, line) → map`
计算点在无限直线上的垂足投影，返回 `{x, y, dist}`。
### `cv.shape.intersect_segments(seg1, seg2) → map`
求两条有限线段的交点与锐角夹角（度），返回 `{ok, x, y, angle}`。
### `cv.shape.fit_circle(points) → map`
对至少 3 个不共线点做最小二乘圆拟合，返回 `{cx, cy, radius, rms}`。
### `cv.shape.intersect_line_circle(line, circle) → vec`
求无限直线与圆（`{cx, cy, radius}`、`{x, y, r}` 或 `[cx, cy, r]`）的 0/1/2 个交点 `[[x, y], ...]`。
### `cv.shape.intersect_circles(c1, c2) → vec`
求两圆的 0/1/2 个交点 `[[x, y], ...]`。

## 特征与相位相关（`cv.feat`）

### `cv.feat.good_features(img, [max_corners=100], [quality=0.01], [min_dist=10], [mask=null], [block_size=3], [use_harris=false], [k=0.04]) → vec`
角点检测（`8u`/`32f` 单通道，Shi-Tomasi 或 Harris），返回 `[[x, y], ...]`。
### `cv.feat.corner_subpix(img, points, [win_size=5], [zero_zone=-1], [max_iter=30], [eps=0.01]) → vec`
亚像素角点精定位（`8u`/`32f` 单通道），返回精化后的 `[[x, y], ...]`。
### `cv.feat.phase_correlate(img1, img2, [use_hann=true]) → map`
频域亚像素全局平移估计（同尺寸单通道图），返回 `{dx, dy, response}`。
### `cv.feat.orb(img, [max_features=500], [scale_factor=1.2], [nlevels=8], [mask=null]) → map`
### `cv.feat.akaze(img, [threshold=0.001], [octaves=4], [mask=null]) → map`
### `cv.feat.sift(img, [max_features=0], [contrast_thr=0.04], [edge_thr=10.0], [sigma=1.6], [mask=null]) → map`
特征点检测与描述子提取（`8u` 图，可选 `8uc1` 掩膜），返回 `{keypoints: [{x, y, size, angle, response, octave}, ...], descriptors: handle | null}`。
### `cv.feat.match(desc1, desc2, [ratio=0.75], [cross_check=false]) → vec<map>`
暴力匹配（`8u` 自动选 Hamming、`32f` 自动选 L2），默认执行 Lowe Ratio Test，返回按距离升序排列的 `[{query_idx, train_idx, distance}, ...]`。

## 标定、去畸变与位姿（`cv.calib`）

### `cv.calib.find_chessboard(img, cols, rows, [sb=true]) → map`
棋盘格内角点检测（默认使用更稳健的扇区版 `SB`），返回 `{found, corners: [[x, y], ...]}`。
### `cv.calib.find_circles_grid(img, cols, rows, [symmetric=true]) → map`
圆点标定板中心提取，返回 `{found, centers: [[x, y], ...]}`。
### `cv.calib.calibrate(obj_pts, img_pts, width, height) → map`
单目相机标定，输入多视角 3D/2D 点集列表，返回 `{rms, K, dist, rvecs, tvecs}`。
### `cv.calib.undistort(img, K, dist, [alpha=-1.0]) → handle`
单张图像去畸变；`alpha` 在 `[0, 1]` 时按 `getOptimalNewCameraMatrix` 重算新内参。
### `cv.calib.init_undistort_map(K, dist, width, height, [alpha=-1.0]) → map`
预计算 `32fc1` 映射表，返回 `{map_x, map_y, new_K}`，可直接喂给 `cv.geom.remap` 高速逐帧去畸变。
### `cv.calib.undistort_points(points, K, dist, [new_K=K]) → vec`
轻量 2D 点级去畸变，返回 `[[x, y], ...]`。
### `cv.calib.find_homography(src, dst, [method="ransac"], [ransac_thresh=3.0]) → map`
鲁棒平面单应性估计（`method`：`ransac` | `lmeds` | `rho` | `all`），返回 `{ok, H, inliers, inlier_count}`，`H` 可直接传给 `cv.geom.warp_perspective` / `xform.perspective`。
### `cv.calib.estimate_affine(src, dst, [mode="partial"], [ransac_thresh=3.0]) → map`
鲁棒 2×3 仿射估计（`mode`：`partial` 4DoF | `full` 6DoF），返回 `{ok, matrix, inliers, inlier_count}`，`matrix` 可直接传给 `cv.geom.warp_affine` / `xform.affine`。
### `cv.calib.solve_pnp(obj_pts, img_pts, K, dist, [ransac=false], [method="iterative"]) → map`
6DoF 位姿估计（`method`：`iterative` | `epnp` | `ippe` | `ippe_square` | `sqpnp`），返回 `{ok, rvec, tvec, inliers}`。
### `cv.calib.project_points(obj_pts, rvec, tvec, K, dist) → vec`
将 3D 点投影到 2D 图像坐标。
### `cv.calib.rodrigues(src) → vec`
3 维旋转向量 `rvec` 与 3×3 旋转矩阵互转。

## 码与靶标（`cv.code`）

### `cv.code.qr_detect(img) → vec<map>`
单/多 QR 二维码定位与解码（内置 `quirc`），返回 `[{text, points: [[x, y], ...]}, ...]`。
### `cv.code.barcode_detect(img) → vec<map>`
1D 零售条码检测与解码（仅支持 EAN-8/13、UPC-A/E），返回 `[{text, type, points}, ...]`。
### `cv.code.aruco_detect(img, [dict="4x4_50"], [valid_bit_thr=-1.0]) → vec<map>`
ArUco / AprilTag 检测（`dict` 支持 `4x4/5x5/6x6/7x7_{50,100,250,1000}` 及 `apriltag_{16h5,25h9,36h10,36h11}`），返回 `[{id, corners: [[x, y], ...]}, ...]`。
### `cv.code.aruco_generate(id, size, [dict="4x4_50"], [border_bits=1]) → handle`
生成指定 ID 与像素边长的 `8uc1` ArUco / AprilTag 靶标图。

## 统计与峰值（`cv.stat`）

### `cv.stat.mean_std(img, [mask=null]) → map`
计算 1–4 通道图像（可选 `8u` 单通道掩膜）的逐通道均值与标准差，返回 `{mean: [...], std: [...]}`。
### `cv.stat.min_max_loc(img, [mask=null]) → map`
求单通道图像全局极值与坐标，返回 `{min_val, max_val, min_loc: [x, y], max_loc: [x, y]}`。
### `cv.stat.count_nonzero(img) → int`
统计单通道图像非零像素数。
### `cv.stat.find_nonzero(img) → vec`
返回单通道图像所有非零像素的 `[x, y]` 坐标列表。
### `cv.stat.hist(img, [bins=256], [range=[0, 256]], [channel=0], [mask=null]) → vec<float>`
计算 `8u`/`16u`/`32f` 图像指定通道的一维直方图，返回长度 `bins` 的频数数组。
### `cv.stat.compare_hist(h1, h2, [method="correl"]) → float`
比对两个等长直方图向量。`method`：`correl` | `chisqr` | `intersect` | `bhattacharyya` | `chisqr_alt` | `kl_div`。
### `cv.stat.reduce(img, dim, [rtype="avg"], [dtype=""]) → handle`
行列归约投影：`dim=0` 压为 1 行、`dim=1` 压为 1 列；`rtype`：`sum` | `avg` | `max` | `min`；`dtype` 可选目标深度。
### `cv.stat.find_peaks(heatmap, thresh, [min_dist=1], [max_count=0], [mode="max"]) → vec<map>`
在单通道响应图中提取局部极值并执行阈值过滤与欧氏距离 NMS，返回按 `score` 排序的 `[{x, y, score}, ...]`；`mode` 为 `"max"`（`>= thresh`）或 `"min"`（`<= thresh`）。
### `cv.stat.sum(img) → vec<float>`
计算 1–4 通道图像逐通道像素总和。
### `cv.stat.integral(img, [dtype="64f"]) → handle`
计算积分图（输出尺寸 `(w+1) × (h+1)`，`dtype`：`32s` | `32f` | `64f`）。
### `cv.stat.kmeans(data, k, [attempts=3], [max_iter=100], [eps=0.1]) → map`
K-Means 聚类（`data` 支持图像句柄或二维数值 `vec`），返回 `{compactness, labels, centers}`。

## 算术（`cv.arith`）

以下二元算子除 `blend`、`magnitude`、`phase` 外，参数 `b` 均支持同规格图像、标量或长度等于通道数的数值 `vec`（1–4 通道）；`mask` 为可选 `8u` 单通道掩膜（传 `null` 表示无掩膜）。

### `cv.arith.add(a, b, [mask=null]) → handle`
### `cv.arith.subtract(a, b, [mask=null]) → handle`
### `cv.arith.absdiff(a, b) → handle`
### `cv.arith.bitwise_and(a, b, [mask=null]) → handle`
### `cv.arith.bitwise_or(a, b, [mask=null]) → handle`
### `cv.arith.bitwise_xor(a, b, [mask=null]) → handle`
### `cv.arith.bitwise_not(img, [mask=null]) → handle`
### `cv.arith.blend(a, b, alpha) → handle`
`out = a * alpha + b * (1 - alpha)`，`alpha` 在 0..1。
### `cv.arith.multiply(a, b, [scale=1.0], [dtype=""]) → handle`
### `cv.arith.divide(a, b, [scale=1.0], [dtype=""]) → handle`
### `cv.arith.convert_abs(img, [alpha=1.0], [beta=0.0]) → handle`
线性缩放取绝对值并转 `8u`（常用于将 `16s` 梯度图安全转 `8u`）。
### `cv.arith.magnitude(gx, gy) → handle`
计算 `32f`/`64f` 图像欧氏幅值 $\sqrt{gx^2 + gy^2}$。
### `cv.arith.phase(gx, gy, [degrees=false]) → handle`
计算 `32f`/`64f` 图像梯度方向角（默认弧度，`degrees=true` 返回角度）。
### `cv.arith.normalize(img, [alpha=0.0], [beta=255.0], [norm_type="minmax"], [dtype=""], [mask=null]) → handle`
`norm_type`：`minmax` | `inf` | `l1` | `l2`；传入 `mask` 时输入须为单通道。
### `cv.arith.min(a, b) → handle`
### `cv.arith.max(a, b) → handle`
### `cv.arith.copy_masked(dst, src_or_val, mask) → handle`
纯函数：克隆 `dst`，在 `mask` 非零处写入 `src` 图像或常量值。
### `cv.arith.compare(a, b, op) → handle`
逐像素比较，输出 `8u`（0/255）掩膜；`op`：`eq` | `ne` | `gt` | `ge` | `lt` | `le`。
### `cv.arith.add_weighted(a, alpha, b, beta, [gamma=0.0], [dtype=""]) → handle`
线性加权组合 `out = a * alpha + b * beta + gamma`。
### `cv.arith.sqrt(img) → handle`
### `cv.arith.log(img) → handle`
### `cv.arith.exp(img) → handle`
逐像素平方根 / 自然对数 / 指数运算（输入为 `32f` 或 `64f`）。
### `cv.arith.pow(img, power) → handle`
逐像素幂运算 `img ^ power`。

## 示例

```ascript
link "bin/links/cv.so" as cv;

var img = cv.imread("in.jpg", "color");
var small = cv.geom.resize(img, 640, 480, "area");
var gray = cv.color.cvt_color(small, "bgr2gray");
var edges = cv.filter.canny(gray, 80, 160);

cv.draw.rect(edges, 10, 10, 120, 60, 0xFFFFFF, 2);
cv.draw.text(edges, "edges", 16, 40, 0.8, 0xFF0000, 2);

var png = cv.imencode(edges, "png", map{"png_compression": 6});
cv.imwrite("out.png", edges);
var info = cv.info(edges);
$io_print("%1x%2, %3 bytes\n", info.width, info.height, $bytes_size(png));
```

## 调试视图

调试器暂停时，变量树里的图像句柄可打开“视图”。cv 为 `cv::Mat` 注册类型名与一行摘要（`宽x高 c通道 深度`），查看时返回 BMP（长边超过 2048 时等比缩放并标注 `scaled`）：

- 8U 的 1/3 通道直接输出；4 通道丢弃 alpha。
- 16U、整型、浮点先归一化到 8U，视图标注“显示已归一化”。
- 2 通道或超过 4 通道不提供视图，调试器显示打开失败。
- `cv::Trace` 句柄注册了文本视图（起止尺寸、有效域约束步数与 3×3 变换矩阵）。
