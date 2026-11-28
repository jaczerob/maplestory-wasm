const results = document.getElementById('results');
const lines = [];
function check(ok, message) { if (!ok) throw Error(message); }
function near(actual, expected, message) {
    check(actual.length === expected.length && actual.every((v, i) => Math.abs(v - expected[i]) <= 1),
        `${message}: got ${actual}, expected ${expected}`);
}
try {
    const response = await fetch('shaders.json');
    check(response.ok, `Loading production shaders failed: HTTP ${response.status}`);
    const shaders = await response.json();
    for (const context of ['webgl', 'webgl2']) {
        const canvas = document.createElement('canvas');
        document.body.append(canvas);
        const gl = canvas.getContext(context, {alpha:true, premultipliedAlpha:false, antialias:false, depth:false});
        check(gl, `${context} unavailable`);
        const program = gl.createProgram();
        for (const [stage, source] of [[gl.VERTEX_SHADER, shaders.vertex], [gl.FRAGMENT_SHADER, shaders.fragment]]) {
            const shader = gl.createShader(stage);
            gl.shaderSource(shader, source); gl.compileShader(shader);
            check(gl.getShaderParameter(shader, gl.COMPILE_STATUS), gl.getShaderInfoLog(shader));
            gl.attachShader(program, shader); gl.deleteShader(shader);
        }
        gl.linkProgram(program);
        check(gl.getProgramParameter(program, gl.LINK_STATUS), gl.getProgramInfoLog(program));
        gl.useProgram(program);
        const uniforms = Object.fromEntries(['atlassize', 'screensize', 'pixels_per_unit', 'yoffset', 'fontregion']
            .map(name => [name, gl.getUniformLocation(program, name)]));
        const buffer = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
        for (const [name, size, type, offset] of [
            ['coord', 4, gl.FLOAT, 0], ['color', 4, gl.FLOAT, 16],
            ['bounds', 4, gl.SHORT, 32], ['texels_per_unit', 2, gl.FLOAT, 40], ['bilinear', 1, gl.FLOAT, 48]]) {
            const attribute = gl.getAttribLocation(program, name);
            check(attribute >= 0, `${name} attribute missing`);
            gl.enableVertexAttribArray(attribute);
            gl.vertexAttribPointer(attribute, size, type, false, 52, offset);
        }
        const texture = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, texture);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 8, 8, 0, gl.RGBA, gl.UNSIGNED_BYTE,
            new Uint8Array(8 * 8 * 4).map((_, i) => i % 4 === 1 ? 255 : i % 4 === 3 ? 255 : 0));
        gl.uniform2f(uniforms.atlassize, 8, 8);
        gl.uniform1i(uniforms.yoffset, 0);
        const red = [255, 0, 0, 255], blue = [0, 0, 255, 255];
        function upload(pixels) {
            gl.texSubImage2D(gl.TEXTURE_2D, 0, 2, 2, 2, 1, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(pixels));
        }
        function draw(width, height = 1, {density = 1, flip = false, region = [2, 2, 4, 3], font = false, solid = false, blend = false, smooth = false} = {}) {
            canvas.width = Math.round(width * density); canvas.height = Math.round(height * density);
            gl.viewport(0, 0, canvas.width, canvas.height);
            gl.uniform2f(uniforms.screensize, width || 1, height);
            gl.uniform2f(uniforms.pixels_per_unit, density, density);
            gl.uniform1i(uniforms.fontregion, font ? 7 : 1);
            const data = new DataView(new ArrayBuffer(4 * 52));
            const [left, top, right, bottom] = solid ? [0, 0, 0, 0] : region;
            const color = solid ? [.25, .5, .75, 1] : [1, 1, 1, 1];
            const vertices = [[0, 0, left, top], [0, height, left, bottom], [width, height, right, bottom], [width, 0, right, top]];
            vertices.forEach((vertex, i) => {
                if (flip) vertex[0] = width - vertex[0];
                [...vertex, ...color].forEach((value, j) => data.setFloat32(i * 52 + j * 4, value, true));
                [left, top, right, bottom].forEach((value, j) => data.setInt16(i * 52 + 32 + j * 2, value, true));
                data.setFloat32(i * 52 + 40, width ? (right - left) / width : 0, true);
                data.setFloat32(i * 52 + 44, (bottom - top) / height, true);
                data.setFloat32(i * 52 + 48, smooth ? 1 : 0, true);
            });
            gl.bufferData(gl.ARRAY_BUFFER, data, gl.STREAM_DRAW);
            gl.clearColor(blend ? 1 : 0, blend ? 1 : 0, blend ? 1 : 0, blend ? 1 : 0); gl.clear(gl.COLOR_BUFFER_BIT);
            if (blend) { gl.enable(gl.BLEND); gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA); }
            else gl.disable(gl.BLEND);
            gl.drawArrays(gl.TRIANGLE_FAN, 0, 4);
            const pixels = new Uint8Array(canvas.width * canvas.height * 4);
            gl.readPixels(0, 0, canvas.width, canvas.height, gl.RGBA, gl.UNSIGNED_BYTE, pixels);
            check(gl.getError() === gl.NO_ERROR, 'WebGL error');
            return [...pixels];
        }
        upload([...red, ...blue]);
        for (const scale of [1, 2, 3]) {
            const expected = Array.from({length:2 * scale}, (_, x) => x < scale ? red : blue).flat();
            near(draw(2 * scale), expected, `integer ${scale}x`);
        }
        near(draw(3), [...red, 128, 0, 128, 255, ...blue], 'fractional edge coverage');
        near(draw(3, 1, {flip:true}), [...blue, 128, 0, 128, 255, ...red], 'flipped bitmap');
        near(draw(3, 1, {density:2}), [...Array(3).fill(red), ...Array(3).fill(blue), ...Array(3).fill(red), ...Array(3).fill(blue)].flat(), 'DPR 2 integer physical scale');
        near(draw(3, 1, {region:[2, 2, 3, 3]}), Array(3).fill(red).flat(), 'cropped region excludes adjacent blue and green atlas pixels');
        near(draw(6, 1, {smooth:true}), [...red, ...red, 170, 0, 85, 255, 85, 0, 170, 255, ...blue, ...blue], 'smooth 3x blends across texels');
        near(draw(1, 1, {smooth:true}), [128, 0, 128, 255], 'smooth downscale matches the sharp path');
        near(draw(1), [128, 0, 128, 255], 'sharp downscale');
        near(draw(6, 1, {smooth:true, region:[2, 2, 3, 3]}), Array(6).fill(red).flat(), 'smooth cropped region stays inside its atlas bounds');
        near(draw(3, 1, {solid:true, smooth:true}), Array(3).fill([64, 128, 191, 255]).flat(), 'smooth flag leaves solid fills unchanged');
        near(draw(3, 1, {font:true, smooth:true}), [255,255,255,212,255,255,255,128,255,255,255,0], 'smooth flag leaves font coverage unchanged');
        near(draw(3, 1, {solid:true}), Array(3).fill([64, 128, 191, 255]).flat(), 'solid rectangle path');
        near(draw(3, 1, {font:true}), [255,255,255,212,255,255,255,128,255,255,255,0], 'existing bilinear font coverage path');
        upload([...red, 0, 0, 255, 0]);
        near(draw(3).slice(4, 8), [255, 0, 0, 128], 'transparent edge has no blue halo');
        near(draw(3, 1, {blend:true}).slice(4, 7), [255, 127, 127], 'straight-alpha blending over white');
        upload(Array(8).fill(0));
        near(draw(3), Array(12).fill(0), 'fully transparent pixels');
        lines.push(`PASS ${context}: integer/fractional scales, DPR 2, flipped and cropped images, smooth filtering, atlas isolation, solid fills, font coverage, transparent edges and blending.`);
        results.textContent = lines.join('\n');
    }
    results.textContent += '\nPASS: all production shader checks.';
} catch (error) {
    results.textContent = [...lines, `FAIL: ${error.message}`].join('\n');
    throw error;
}
