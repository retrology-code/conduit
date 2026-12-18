// Conduit for the web: the C core compiled to WebAssembly, drawn with WebGL 1. MIT licence.
// Usage: <canvas id="conduit"></canvas><script src="conduit.js" data-wasm="conduit.wasm"></script>
// URL options: ?classic&joints=elbow|ball|mixed|cycle&single&speed=24&metal&rare=teapot|valve|both&odds=1000
(async function () {
  const me = document.currentScript;
  const canvas = document.getElementById(me?.dataset.canvas || 'conduit');
  const q = new URLSearchParams(location.search);
  const gl = canvas.getContext('webgl', { antialias: true, alpha: false });
  if (!gl) { canvas.replaceWith(Object.assign(document.createElement('p'), { textContent: 'Conduit needs WebGL.' })); return; }

  const bytes = await (await fetch(me?.dataset.wasm || 'conduit.wasm')).arrayBuffer();
  const { instance } = await WebAssembly.instantiate(bytes, { env: { sin: Math.sin, cos: Math.cos, tan: Math.tan } });
  const W = instance.exports;

  const jointsIdx = { elbow: 0, ball: 1, mixed: 2, cycle: 3 }[q.get('joints')] ?? 2;
  const rareIdx = { teapot: 0, valve: 1, both: 2 }[q.get('rare')] ?? 0;
  const metal = q.has('metal');
  function resize() {
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    canvas.width = Math.round(canvas.clientWidth * dpr);
    canvas.height = Math.round(canvas.clientHeight * dpr);
  }
  resize();
  W.cw_init(canvas.width / canvas.height, (Math.random() * 4294967295) >>> 0, q.has('classic') ? 1 : 0,
            jointsIdx, q.has('single') ? 0 : 1, +(q.get('speed') || 24), +(q.get('odds') || 1000), rareIdx);
  addEventListener('resize', () => { resize(); W.cw_aspect(canvas.width / canvas.height); });

  const vs = `attribute vec3 p; attribute vec3 n; uniform mat4 mv, pr; varying vec3 vn, vp;
    void main() { vec4 e = mv * vec4(p, 1.0); vp = e.xyz; vn = mat3(mv) * n; gl_Position = pr * e; }`;
  const fs = `precision mediump float; varying vec3 vn, vp; uniform vec4 col; uniform float shin, specK;
    void main() {
      vec3 N = normalize(vn), V = normalize(-vp);
      vec3 L0 = normalize(vec3(-0.45, 0.75, 0.55)), L1 = normalize(vec3(0.6, -0.3, 0.4));
      float d0 = max(dot(N, L0), 0.0), d1 = max(dot(N, L1), 0.0);
      float s = pow(max(dot(N, normalize(L0 + V)), 0.0), shin) * specK;
      vec3 c = col.rgb * (0.22 + d0 + 0.28 * d1) + vec3(s);
      gl_FragColor = vec4(c, col.a);
    }`;
  const bgvs = `attribute vec2 p; varying float t; void main() { t = p.y * 0.5 + 0.5; gl_Position = vec4(p, 0.0, 1.0); }`;
  const bgfs = `precision mediump float; varying float t;
    void main() { gl_FragColor = vec4(mix(vec3(0.02, 0.02, 0.04), vec3(0.10, 0.12, 0.16), t), 1.0); }`;
  function prog(v, f) {
    const pr = gl.createProgram();
    for (const [type, src] of [[gl.VERTEX_SHADER, v], [gl.FRAGMENT_SHADER, f]]) {
      const s = gl.createShader(type); gl.shaderSource(s, src); gl.compileShader(s);
      if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s));
      gl.attachShader(pr, s);
    }
    gl.linkProgram(pr);
    return pr;
  }
  const P = prog(vs, fs), B = prog(bgvs, bgfs);
  const loc = { p: gl.getAttribLocation(P, 'p'), n: gl.getAttribLocation(P, 'n'), mv: gl.getUniformLocation(P, 'mv'),
                pr: gl.getUniformLocation(P, 'pr'), col: gl.getUniformLocation(P, 'col'),
                shin: gl.getUniformLocation(P, 'shin'), specK: gl.getUniformLocation(P, 'specK') };
  const bgBuf = gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER, bgBuf);
  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1]), gl.STATIC_DRAW);

  // One pair of VBOs per scene item; the scene only appends, and empties at each screen change.
  let bufs = [];
  function upload(ptr, count) {
    if (!count) return null;
    const b = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, b);
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(W.memory.buffer, ptr, count * 6), gl.STATIC_DRAW);
    return { b, count };
  }

  function draw() {
    const w = canvas.width, h = canvas.height, n = W.cw_count();
    gl.viewport(0, 0, w, h);
    gl.disable(gl.DEPTH_TEST); gl.disable(gl.BLEND);
    gl.useProgram(B);
    gl.bindBuffer(gl.ARRAY_BUFFER, bgBuf);
    const bp = gl.getAttribLocation(B, 'p');
    gl.enableVertexAttribArray(bp); gl.vertexAttribPointer(bp, 2, gl.FLOAT, false, 0, 0);
    gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
    gl.disableVertexAttribArray(bp);
    gl.clear(gl.DEPTH_BUFFER_BIT);

    if (n < bufs.length) { for (const x of bufs) { if (x.body) gl.deleteBuffer(x.body.b); if (x.brass) gl.deleteBuffer(x.brass.b); } bufs = []; }
    for (let i = bufs.length; i < n; i++) {
      W.cw_item(i);
      bufs.push({ body: upload(W.cw_v(), W.cw_n()), brass: upload(W.cw_bv(), W.cw_bn()) });
    }

    const f = 1 / Math.tan(Math.PI / 4), a = w / h, zn = 1, zf = 400;
    const pr = [f / a, 0, 0, 0, 0, f, 0, 0, 0, 0, (zf + zn) / (zn - zf), -1, 0, 0, 2 * zf * zn / (zn - zf), 0];
    const y = W.cw_yaw() * Math.PI / 180, c = Math.cos(y), s = Math.sin(y);
    const mv = [c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, 0, 0, -75, 1];
    gl.enable(gl.DEPTH_TEST); gl.depthFunc(gl.LEQUAL);
    gl.enable(gl.BLEND); gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
    gl.useProgram(P);
    gl.uniformMatrix4fv(loc.pr, false, pr); gl.uniformMatrix4fv(loc.mv, false, mv);
    gl.uniform1f(loc.shin, metal ? 60 : 28); gl.uniform1f(loc.specK, metal ? 0.9 : 0.45);
    gl.enableVertexAttribArray(loc.p); gl.enableVertexAttribArray(loc.n);
    for (let i = 0; i < n; i++) {
      W.cw_item(i);
      const alpha = W.cw_a();
      if (alpha <= 0.001) continue;
      for (const [part, rgb] of [[bufs[i].body, [W.cw_r(), W.cw_g(), W.cw_b()]], [bufs[i].brass, [0.80, 0.62, 0.28]]]) {
        if (!part) continue;
        gl.uniform4f(loc.col, rgb[0], rgb[1], rgb[2], alpha);
        gl.bindBuffer(gl.ARRAY_BUFFER, part.b);
        gl.vertexAttribPointer(loc.p, 3, gl.FLOAT, false, 24, 0);
        gl.vertexAttribPointer(loc.n, 3, gl.FLOAT, false, 24, 12);
        gl.drawArrays(gl.TRIANGLES, 0, part.count);
      }
    }
  }

  let last = performance.now();
  function frame(t) {
    W.cw_tick(Math.min((t - last) / 1000, 0.5));
    last = t;
    draw();
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(frame);
  canvas.addEventListener('dblclick', () => canvas.requestFullscreen?.());
})();
