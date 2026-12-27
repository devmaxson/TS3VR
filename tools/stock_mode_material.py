"""Reproject the measured Stock Puck material into the spatial mode buttons."""

import numpy as np
from PIL import Image


TILE = 256
LAYERS = 4
GLOW_SPAN = 2
OPAQUE = 222
DISPLAY_WHITE = 255
# Matches the 21-pixel rounded outline of the 246-pixel spatial button face.
CORNER_RADIUS = 21 / 246


def to_linear(rgb):
    display = rgb / DISPLAY_WHITE
    return .4 * display / (1.4 - display)


def linear_tile(rgb, alpha=None, dither=False):
    if dither:
        bayer = np.array([[0, 2], [3, 1]])
        for _ in range(2):
            bayer = np.block([[4*bayer, 4*bayer+2], [4*bayer+3, 4*bayer+1]])
        noise = np.tile((bayer+.5)/64, (TILE//8,TILE//8))
        rgb = np.floor(rgb * 255 + noise[..., None]) / 255
    rgb = np.clip(rgb, 0, 1)
    encoded = np.where(rgb <= .0031308, rgb * 12.92, 1.055 * rgb ** (1 / 2.4) - .055)
    image = Image.fromarray(np.rint(encoded * 255).astype(np.uint8)).convert("RGBA")
    if alpha is not None:
        image.putalpha(Image.fromarray(np.rint(np.clip(alpha, 0, 1) * 255).astype(np.uint8)))
    return image


def extents(opaque):
    """First and last opaque column for each row, plus row lengths."""
    first = np.argmax(opaque, axis=1)
    last = opaque.shape[1] - 1 - np.argmax(opaque[:, ::-1], axis=1)
    return first, last, np.sum(opaque, axis=1)


def basis(u, v):
    return np.stack((np.ones_like(u), u, v, v*v, u*v, u*u), axis=-1)


def robust_fit(design, rgb, cutoff):
    fitted = np.linalg.lstsq(design, rgb, rcond=None)[0]
    for _ in range(4):
        error = np.linalg.norm(design @ fitted - rgb, axis=1)
        weight = np.sqrt(np.minimum(1, cutoff / np.maximum(error, 1e-6)))[:, None]
        fitted = np.linalg.lstsq(design * weight, rgb * weight, rcond=None)[0]
    return fitted


def sampled_facet(residual, opaque, reverse=False):
    # Align scanlines to their own opaque edge before fitting along the face.
    # This removes Stock's oblique outline while retaining its cross-section.
    if reverse:
        residual, opaque = residual[:, ::-1], opaque[:, ::-1]
    start, _, lengths = extents(opaque)
    scan_lines = np.arange(len(opaque))
    lines = (lengths >= .72 * np.max(lengths)) & (scan_lines > len(opaque)*.10) & (
        scan_lines < len(opaque)*.88)
    scan_lines, start = scan_lines[lines], start[lines]
    distance = np.arange(7)
    samples = residual[scan_lines[:, None], start[:, None] + distance]
    # The right and lower facets have a low-contrast inner shadow shoulder.
    # Keep it when it continues the darkening measured at the outer edge.
    strength = -samples[:,:,2] if reverse else samples[:,:,2]
    peak = np.max(strength[:, :3], axis=1, keepdims=True)
    significant = strength >= np.maximum(3 if reverse else 6, .13 * peak)
    # Fit the contiguous edge only. A second feature deeper inside can be a
    # glyph or its shadow and does not belong to the bevel.
    width = max(1, round(float(np.median(np.cumprod(significant, axis=1).sum(axis=1)))))
    line_pos = (scan_lines + .5) / len(opaque)
    along = np.stack((np.ones_like(line_pos), line_pos, line_pos**2), axis=-1)
    coefficients = np.array([robust_fit(along, strip, 9.0)
                             for strip in samples[:, :width].transpose(1, 0, 2)])
    return width, coefficients


def shade_facet(distance, position, coefficients):
    extent = len(coefficients)
    along = np.stack((np.ones_like(position), np.clip(position,.10,.88),
                      np.clip(position,.10,.88)**2), axis=-1)
    # The first measured texel is at half a texel. Keep the final transition
    # to the inner face confined to one measured texel too.
    cell = np.clip(distance - .5, 0, extent)
    lo = cell.astype(int)
    hi = np.minimum(lo+1, extent)
    fraction = (cell-lo)[..., None, None]
    values = np.concatenate((coefficients, np.zeros_like(coefficients[:1])), axis=0)
    return np.einsum("...i,...ij->...j", along, values[lo]*(1-fraction)+values[hi]*fraction)


def rounded_facets(s, t, height, edges):
    def contour_inset(position):
        # A scanline meets the circular corner inward of the straight side.
        # Its offset tends to zero with a flat slope at each tangent.
        r = CORNER_RADIUS
        curve = np.maximum(0, r - np.minimum(position, 1-position))
        return r - np.sqrt(np.maximum(0, r*r - curve*curve))

    x_inset, y_inset = contour_inset(t), contour_inset(s)
    offsets = (s-x_inset, t-y_inset, 1-s-x_inset, 1-t-y_inset)
    tangents = (t, s, t, s)
    bands = [shade_facet(p * height, along, profile)
             for p, along, (_, profile) in zip(offsets, tangents, edges)]
    # End the lit left side as the lower corner turns toward the underside.
    # This leaves one continuous dark lower bevel and avoids a reflected hook.
    turn = np.clip((t - (1-CORNER_RADIUS)) / CORNER_RADIUS, 0, 1)
    bands[0] *= (1 - turn**2 * (3 - 2*turn))[..., None]
    # The profiles already meet the same contour at the corner. Blend their
    # measured light and shadow shoulders through the whole intersection.
    weights = np.sum(np.square(bands), axis=-1)
    return (np.sum(np.stack(bands) * weights[..., None], axis=0) /
            np.maximum(1e-9, weights.sum(axis=0))[..., None])


def facet_layer(base, shade):
    # Solve source-over in linear light. This is the least opacity that
    # reconstructs the measured normal relief using RGB in the unit range.
    # Light below it is attenuated by the relief, including its soft shoulder.
    delta = shade - base
    limit = np.where(delta > 0, 1-base, base)
    alpha = np.max(np.abs(delta) / np.maximum(limit, 1e-6), axis=-1)
    pigment = base + delta / np.maximum(alpha[..., None], 1e-6)
    return linear_tile(pigment, alpha)


def source_material(normal):
    photo = np.asarray(normal.convert("RGBA"), dtype=float)
    rgb, opaque = photo[:, :, :3], photo[:, :, 3] >= OPAQUE
    height, width = opaque.shape
    ly, ry, _ = extents(opaque)
    tx, bx, _ = extents(opaque.T)
    x, y = np.meshgrid(np.arange(width), np.arange(height))
    u = (x - ly[:, None]) / np.maximum(1, ry-ly)[:, None]
    v = (y + .5) / height
    interior = (opaque & (x >= ly[:, None] + 6) & (x <= ry[:, None] - 4) &
                (y >= tx[None, :] + 4) & (y <= bx[None, :] - 4) & (rgb[:,:,0] < 85))
    design = basis(u, v)
    plate_fit = robust_fit(design[interior], rgb[interior], 4)
    stock_face = np.clip(design @ plate_fit, 0, 255)
    residual = rgb - stock_face
    edges = [sampled_facet(residual, opaque), sampled_facet(residual.transpose(1,0,2), opaque.T),
             sampled_facet(residual, opaque, True),
             sampled_facet(residual.transpose(1,0,2), opaque.T, True)]

    q = (np.arange(TILE) + .5) / TILE
    s, t = np.meshgrid(q, q)
    base = np.clip(basis(s, t) @ plate_fit, 0, 255)
    cap_height = np.median((bx-tx+1)[width*3//8:width*5//8])
    blend = rounded_facets(s, t, cap_height, edges)
    shaded = np.clip(base + blend, 0, 255)
    measurements = dict(height_texels=int(cap_height), widths_texels=[n for n, _ in edges],
                        fit_mae_RGB=np.mean(np.abs(residual[interior]), axis=0).round(2).tolist())
    linear_base = to_linear(base)
    return (photo, stock_face, linear_tile(linear_base, dither=True),
            facet_layer(linear_base, to_linear(shaded)), measurements)


def blurred_mask(mask, sigma):
    radius = max(1, int(np.ceil(3 * sigma)))
    offset = np.arange(-radius, radius+1)
    kernel = np.exp(-.5 * (offset/sigma)**2)
    kernel /= np.sum(kernel)
    for axis in (0, 1):
        mask = np.apply_along_axis(lambda line: np.convolve(
            np.pad(line, radius), kernel, mode="valid"), axis, mask)
    return mask


def halo_terms(mask, width, fractions):
    return np.stack([blurred_mask(mask, width * sigma) for sigma in fractions], axis=-1)


def nonnegative_fit(design, target):
    coefficients = np.zeros((design.shape[1], 3))
    for _ in range(32):
        for i, kernel in enumerate(design.T):
            residual = target - (design @ coefficients - kernel[:, None] * coefficients[i])
            coefficients[i] = np.maximum(0, kernel @ residual / (kernel @ kernel))
    return coefficients


def glow_tiles(photo, stock_face, stock_states, glyph_bounds, crisp_glyph):
    normal = photo[:, :, :3]
    x, y, right, bottom = glyph_bounds
    local = np.zeros(normal.shape[:2], dtype=bool)
    local[y:bottom, x:right] = True
    normal_ink = np.median(normal[local & (normal[:,:,0] > 137)], axis=0)
    colour_span = normal_ink - stock_face
    source_coverage = np.clip(np.sum((normal-stock_face)*colour_span,axis=-1) /
                             np.sum(colour_span**2,axis=-1), 0, 1) * local
    source_coverage[source_coverage < .10] = 0
    opaque = photo[:,:,3] >= 249
    eligible = opaque & (source_coverage < .06) & (normal[:,:,0] < 128)
    fractions = (.021, .055, .112, .205)
    source_terms = halo_terms(source_coverage, max(right-x,bottom-y), fractions)

    # Install the same glyph silhouette in the centre of a padded canvas.
    # The runtime maps this canvas to twice the glyph's on-screen rectangle.
    mask = Image.new("L", (TILE, TILE))
    extent = TILE//GLOW_SPAN
    offset = (TILE-extent)//2
    coverage = crisp_glyph.getchannel("A").resize((extent,extent), Image.Resampling.LANCZOS)
    mask.paste(coverage, (offset,offset))
    output = np.asarray(mask,dtype=float) / 255
    visible = np.argwhere(output >= .50)
    glyph_extent = np.max(np.ptp(visible, axis=0)) + 1
    output_terms = halo_terms(output, glyph_extent, fractions)
    normal_linear = to_linear(normal)
    # The texture uses straight alpha so the runtime can keep the glow,
    # symbol and material as three independent layers on its linear target.
    reference = np.median(to_linear(stock_face[local]), axis=0)
    layers, metrics = [], []
    for frame in stock_states:
        target = to_linear(np.asarray(frame)[:,:,:3]) - normal_linear
        coefficients = nonnegative_fit(source_terms[eligible], target[eligible])
        delta = output_terms @ coefficients
        alpha = np.max(delta / (1-reference), axis=-1)
        ink = reference + delta / np.maximum(alpha[...,None], 1e-6)
        layers.append(linear_tile(ink, alpha))
        metrics.append(dict(kernel_fractions=fractions, fit=coefficients.round(4).tolist(),
                            peak_alpha=round(float(alpha.max()), 4)))
    return layers, metrics


def mode_material(art, glyph_bounds, crisp_glyph):
    source, stock_face, plate, bevel, measures = source_material(art[0])
    glow, effects = glow_tiles(source, stock_face, art[2:4], glyph_bounds, crisp_glyph)
    measures["glow"] = effects
    return (plate, bevel, *glow), measures
