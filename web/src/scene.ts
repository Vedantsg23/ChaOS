// The thing ChaOS runs on: a slab of dark glass with a cable and a plug. At the
// top of the page you're so close that it fills the window.
import * as THREE from "three";
import { RoundedBoxGeometry } from "three/addons/geometries/RoundedBoxGeometry.js";

const HEIGHT = 2;
const FLOOR = -1.32;
const EYE = 10;
const FOV = 32;
const fill = HEIGHT / 2 / Math.tan((FOV / 2) * (Math.PI / 180)); // from here the slab fills the window exactly

export interface Pose { x: number; y: number; z: number; rx: number; ry: number; open: number; plug: number; }

const screen_shader = {
  vertexShader: /* glsl */ `
    varying vec2 v_uv; varying vec3 v_at;
    void main() { v_uv = uv; vec4 w = modelMatrix * vec4(position, 1.0); v_at = w.xyz; gl_Position = projectionMatrix * viewMatrix * w; }`,
  fragmentShader: /* glsl */ `
    uniform sampler2D picture; uniform float power, mirror, floor_y; varying vec2 v_uv; varying vec3 v_at;
    void main() {
      vec3 c = texture2D(picture, vec2(v_uv.x, 1.0 - v_uv.y)).bgr * power;
      if (mirror > 0.5) { float deep = floor_y - v_at.y; if (deep < 0.0) discard; gl_FragColor = vec4(c * 0.42 * exp(-deep * 1.9), 1.0); }
      else gl_FragColor = vec4(c, 1.0);
    }`,
};

export class Scene {
  readonly renderer: THREE.WebGLRenderer;
  private scene = new THREE.Scene();
  private camera = new THREE.PerspectiveCamera(FOV, 1, 0.1, 60);
  private slab = new THREE.Group();
  private face!: THREE.Mesh;
  private body!: THREE.Mesh;
  private mirror!: THREE.Mesh;
  private picture = new THREE.DataTexture(new Uint8Array(4), 1, 1, THREE.RGBAFormat);
  private uniforms = { picture: { value: this.picture as THREE.Texture }, power: { value: 1 }, mirror: { value: 0 }, floor_y: { value: FLOOR } };
  private reflected = { ...this.uniforms, mirror: { value: 1 } };
  private room = new THREE.Group(); // everything that only exists once you step back
  private layers: { mesh: THREE.Mesh; canvas: HTMLCanvasElement; texture: THREE.CanvasTexture; place: THREE.Vector3; name: string }[] = [];
  private plug = new THREE.Group();
  private socket = new THREE.Group();
  private ring!: THREE.Mesh;
  private cable!: THREE.Mesh;
  private stars!: THREE.Points;
  private aspect = 1.6;
  pose: Pose = { x: 0, y: 0, z: 0, rx: 0, ry: 0, open: 0, plug: 1 };
  plugged = 1; // 1: in the socket, 0: on the floor

  constructor(readonly canvas: HTMLCanvasElement) {
    this.renderer = new THREE.WebGLRenderer({ canvas, antialias: true, powerPreference: "high-performance" });
    this.renderer.setClearColor(0x04060d);
    this.renderer.toneMapping = THREE.ACESFilmicToneMapping;
    this.camera.position.set(0, 0, EYE);
    this.light();
    this.build();
  }

  private light() {
    // What the glass reflects: a dark room with two long lamps.
    const room = new THREE.Scene();
    room.background = new THREE.Color(0x05070e);
    const lamp = (w: number, h: number, x: number, y: number, z: number, colour: number, power: number) => {
      const m = new THREE.Mesh(new THREE.PlaneGeometry(w, h), new THREE.MeshBasicMaterial({ color: new THREE.Color(colour).multiplyScalar(power), side: THREE.DoubleSide }));
      m.position.set(x, y, z);
      m.lookAt(0, 0, 0);
      room.add(m);
    };
    lamp(9, 0.7, 0, 5, 2, 0x9fd0ff, 9);
    lamp(0.6, 7, -6, 1, 3, 0x4aa8ff, 7);
    lamp(0.5, 5, 6, 0, 1, 0xffb35c, 8);
    const maker = new THREE.PMREMGenerator(this.renderer);
    this.scene.environment = maker.fromScene(room, 0.02).texture;
    maker.dispose();
    const key = new THREE.DirectionalLight(0xbfdfff, 1.4);
    key.position.set(-2, 5, 6);
    this.scene.add(key);
  }

  private build() {
    const glass = new THREE.MeshPhysicalMaterial({ color: 0x07090f, roughness: 0.16, metalness: 0.55, clearcoat: 1, clearcoatRoughness: 0.08 });
    this.face = new THREE.Mesh(new THREE.PlaneGeometry(1, 1), new THREE.ShaderMaterial({ ...screen_shader, uniforms: this.uniforms, toneMapped: false }));
    this.face.position.z = 0.0365;
    this.body = new THREE.Mesh(new THREE.BoxGeometry(1, 1, 0.07), glass);
    this.slab.add(this.body, this.face);
    this.mirror = new THREE.Mesh(this.face.geometry, new THREE.ShaderMaterial({ ...screen_shader, uniforms: this.reflected, side: THREE.DoubleSide, toneMapped: false, transparent: true, blending: THREE.AdditiveBlending, depthWrite: false }));
    this.mirror.matrixAutoUpdate = false;
    this.mirror.renderOrder = -1;
    this.scene.add(this.slab, this.mirror, this.room);

    const floor = new THREE.Mesh(new THREE.PlaneGeometry(40, 24), new THREE.MeshBasicMaterial({ color: 0x04060d, toneMapped: false, depthWrite: false }));
    floor.rotation.x = -Math.PI / 2;
    floor.position.set(0, FLOOR, 0);
    floor.renderOrder = -2;
    this.room.add(floor);

    const dark = new THREE.MeshPhysicalMaterial({ color: 0x10141d, roughness: 0.38, metalness: 0.25, clearcoat: 0.6 });
    const pale = new THREE.MeshPhysicalMaterial({ color: 0xd9e3ee, roughness: 0.35, clearcoat: 0.8 });
    const brass = new THREE.MeshStandardMaterial({ color: 0xe2b15c, roughness: 0.22, metalness: 1 });
    // the socket: a small post that stands on the floor
    const post = new THREE.Mesh(new RoundedBoxGeometry(0.3, 0.62, 0.42, 4, 0.06), dark);
    post.position.y = 0.31;
    this.ring = new THREE.Mesh(new THREE.TorusGeometry(0.155, 0.012, 10, 48), new THREE.MeshBasicMaterial({ color: 0x8fd0ff }));
    this.ring.rotation.y = Math.PI / 2;
    this.ring.position.set(0.153, 0.37, 0);
    const plate = new THREE.Mesh(new THREE.CylinderGeometry(0.135, 0.135, 0.02, 40), pale);
    plate.rotation.z = Math.PI / 2;
    plate.position.set(0.15, 0.37, 0);
    this.socket.add(post, this.ring, plate);
    for (const z of [-0.045, 0.045]) {
      const hole = new THREE.Mesh(new THREE.CylinderGeometry(0.019, 0.019, 0.003, 20), new THREE.MeshBasicMaterial({ color: 0x020306 }));
      hole.rotation.z = Math.PI / 2;
      hole.position.set(0.161, 0.37, z);
      this.socket.add(hole);
    }
    this.room.add(this.socket);
    // the plug
    const head = new THREE.Mesh(new THREE.CylinderGeometry(0.105, 0.085, 0.17, 32), pale);
    head.rotation.z = Math.PI / 2;
    head.position.x = 0.085;
    const neck = new THREE.Mesh(new THREE.CylinderGeometry(0.03, 0.05, 0.16, 20), dark);
    neck.rotation.z = Math.PI / 2;
    neck.position.x = 0.24;
    this.plug.add(head, neck);
    for (const z of [-0.045, 0.045]) {
      const pin = new THREE.Mesh(new THREE.CapsuleGeometry(0.014, 0.1, 4, 12), brass);
      pin.rotation.z = Math.PI / 2;
      pin.position.set(-0.055, 0, z);
      this.plug.add(pin);
    }
    this.room.add(this.plug);
    this.cable = new THREE.Mesh(new THREE.BufferGeometry(), new THREE.MeshStandardMaterial({ color: 0x161b26, roughness: 0.55 }));
    this.cable.frustumCulled = false;
    this.room.add(this.cable);

    const many = 900, at = new Float32Array(many * 3);
    for (let i = 0; i < many; i++) at.set([(Math.random() - 0.5) * 46, Math.random() * 16 + FLOOR + 0.4, -6 - Math.random() * 18], i * 3);
    const dot = document.createElement("canvas"), g = dot.getContext("2d")!;
    dot.width = dot.height = 32;
    const soft = g.createRadialGradient(16, 16, 0, 16, 16, 16);
    for (const [q, a] of [[0, 1], [0.25, 0.8], [0.5, 0.22], [1, 0]]) soft.addColorStop(q, `rgb(255 255 255 / ${a})`);
    g.fillStyle = soft;
    g.fillRect(0, 0, 32, 32);
    this.stars = new THREE.Points(
      new THREE.BufferGeometry().setAttribute("position", new THREE.BufferAttribute(at, 3)),
      new THREE.PointsMaterial({ map: new THREE.CanvasTexture(dot), color: 0x9fc4ee, size: 0.075, transparent: true, blending: THREE.AdditiveBlending, depthWrite: false }),
    );
    this.room.add(this.stars);

    for (const name of ["canvas", "sums", "bell", "calendar", "shapes", "kernel", "log"]) this.add_layer(name);
  }

  private add_layer(name: string) {
    const wide = name === "canvas" || name === "kernel" || name === "log";
    const canvas = document.createElement("canvas");
    canvas.height = 300;
    canvas.width = wide ? 1680 : 410;
    const texture = new THREE.CanvasTexture(canvas);
    texture.colorSpace = THREE.SRGBColorSpace;
    texture.anisotropy = 4;
    const mesh = new THREE.Mesh(new THREE.PlaneGeometry(1, 1), new THREE.MeshBasicMaterial({ map: texture, transparent: true, toneMapped: false, side: THREE.DoubleSide, depthWrite: false }));
    mesh.visible = false;
    this.slab.add(mesh);
    this.layers.push({ mesh, canvas, texture, place: new THREE.Vector3(), name });
  }

  resize(width: number, height: number, ratio: number) {
    this.renderer.setPixelRatio(ratio);
    this.renderer.setSize(width, height, false);
    this.camera.aspect = width / height;
    this.camera.updateProjectionMatrix();
    this.aspect = width / height;
    const w = HEIGHT * this.aspect;
    this.face.scale.set(w, HEIGHT, 1);
    this.body.scale.set(w + 0.03, HEIGHT + 0.03, 1);
    // layers, from the front to the back
    const h = 0.49;
    for (const l of this.layers) {
      const i = ["sums", "bell", "calendar", "shapes"].indexOf(l.name);
      if (i >= 0) {
        l.mesh.scale.set(w * 0.208, h, 1);
        l.place.set((i - 1.5) * w * 0.25, 0, 1);
      } else {
        l.mesh.scale.set(w * 0.86, h, 1);
        l.place.set(0, 0, l.name === "canvas" ? 0 : l.name === "kernel" ? 2 : 3);
      }
    }
  }

  // The newest picture from the memory of the graphics card.
  show(frame: { data: Uint8Array; width: number; height: number } | null) {
    if (!frame) return;
    const image = this.picture.image as { width: number; height: number; data: Uint8Array };
    if (image.width !== frame.width || image.height !== frame.height) {
      this.picture.dispose();
      this.picture = new THREE.DataTexture(frame.data as never, frame.width, frame.height, THREE.RGBAFormat);
      this.picture.minFilter = this.picture.magFilter = THREE.LinearFilter;
      this.picture.generateMipmaps = false;
      this.uniforms.picture.value = this.reflected.picture.value = this.picture;
    } else image.data = frame.data;
    this.picture.needsUpdate = true;
  }

  power(on: number) {
    this.uniforms.power.value = this.reflected.power.value = on;
    (this.ring.material as THREE.MeshBasicMaterial).color.set(this.plugged > 0.9 ? 0x8fd0ff : 0xffa64a);
  }

  layer_canvas(name: string) {
    return this.layers.find((l) => l.name === name);
  }

  plug_hit(x: number, y: number): boolean {
    if (this.pose.plug < 0.5) return false;
    const ray = new THREE.Raycaster();
    ray.params.Points.threshold = 0;
    ray.setFromCamera(new THREE.Vector2(x * 2 - 1, 1 - y * 2), this.camera);
    const near = new THREE.Box3().setFromObject(this.plug).union(new THREE.Box3().setFromObject(this.socket)).expandByScalar(0.12);
    return ray.ray.intersectsBox(near);
  }

  draw(time: number) {
    const p = this.pose;
    const away = THREE.MathUtils.clamp(Math.abs(p.z - (EYE - fill)) * 1.5, 0, 1);
    this.room.visible = this.mirror.visible = away > 0.001;
    this.slab.position.set(p.x, p.y + Math.sin(time * 0.7) * 0.025 * away * (1 - p.open), p.z - 0.0365);
    this.slab.rotation.set(p.rx, p.ry + Math.sin(time * 0.43) * 0.012 * away, 0);
    this.body.visible = away > 0.001;

    // Opened up: the screen on top, below it the programs, the kernel, and the disk at the bottom.
    const open = p.open, w = HEIGHT * this.aspect, scale = 1 - open * 0.38;
    this.face.position.set(0, open * 0.98, 0.0365);
    this.face.scale.set(w * scale, HEIGHT * scale, 1);
    this.body.position.set(0, open * 0.98, 0);
    this.body.scale.set((w + 0.03) * scale, (HEIGHT + 0.03) * scale, 1);
    for (const l of this.layers) {
      const row = l.place.z;
      l.mesh.visible = open > 0.02;
      (l.mesh.material as THREE.MeshBasicMaterial).opacity = THREE.MathUtils.smoothstep(open, 0.3, 0.95);
      l.mesh.position.set(l.place.x * 0.86, (0.06 - row * 0.53) * open + (1 - open) * (0.4 - row * 0.1), 0.16 + (3 - row) * -0.05 + (row === 1 ? 0.1 : 0));
    }

    this.slab.updateMatrixWorld();
    const flip = new THREE.Matrix4().makeScale(1, -1, 1);
    flip.setPosition(0, 2 * FLOOR, 0);
    this.mirror.matrix.multiplyMatrices(flip, this.face.matrixWorld);
    this.mirror.matrixWorldNeedsUpdate = true;

    this.socket.visible = this.plug.visible = this.cable.visible = p.plug > 0.01 && away > 0.2;
    if (this.socket.visible) {
      const sx = p.x - (this.aspect > 1 ? this.aspect * 0.62 : 0.5), sz = p.z + 0.75;
      this.socket.position.set(sx, FLOOR, sz);
      this.socket.rotation.y = -0.35;
      const out = 1 - this.plugged, fall = Math.min(1, Math.max(0, (out - 0.35) / 0.65));
      const dir = new THREE.Vector3(Math.cos(0.35), 0, Math.sin(0.35));
      this.plug.position.set(sx, FLOOR + 0.37 - fall * fall * 0.265, sz).addScaledVector(dir, 0.17 + Math.min(out, 0.5) * 0.5 + fall * 0.18);
      this.plug.rotation.set(0, -0.35 - fall * 0.5, -fall * 0.06);
      const tail = new THREE.Vector3(0.32, 0, 0).applyEuler(this.plug.rotation).add(this.plug.position);
      const back = this.slab.localToWorld(new THREE.Vector3(0.0, -HEIGHT / 2, -0.03));
      const curve = new THREE.CatmullRomCurve3([
        back, back.clone().add(new THREE.Vector3(0.02, -0.2, -0.16)), new THREE.Vector3(back.x + 0.5, FLOOR + 0.025, back.z + 0.15),
        new THREE.Vector3((back.x + tail.x) / 2 + 0.35, FLOOR + 0.025, sz + 0.34), new THREE.Vector3(tail.x + 0.34, FLOOR + 0.03 + (tail.y - FLOOR) * 0.25, tail.z + 0.12), tail,
      ]);
      this.cable.geometry.dispose();
      this.cable.geometry = new THREE.TubeGeometry(curve, 72, 0.02, 8);
    }
    this.stars.rotation.y = Math.sin(time * 0.03) * 0.06; // they stay behind the slab
    this.renderer.render(this.scene, this.camera);
  }

  // Where the slab stands so that it fills the window.
  static near(): Pose {
    return { x: 0, y: 0, z: EYE - fill, rx: 0, ry: 0, open: 0, plug: 0 };
  }
}
