// neon-bg.js — Web Component + auto‑injection
// Version propre et corrigée

class NeonLogoBg extends HTMLElement {
  static get observedAttributes() {
    return ["duration", "mask-neon", "paused", "z-index", "offset-y", "scale"];
  }

  constructor() {
    super();
    this.attachShadow({ mode: "open" });

    this._cfg = {
      duration: 15,
      maskNeon: false,
      paused: false,
      zIndex: 0,
      offsetY: 0,
      scale: 1,
    };

    this._style = document.createElement("style");
    this._wrap = document.createElement("div");

    Object.assign(this._wrap.style, {
      position: "fixed",
      inset: "0",
      pointerEvents: "none",
      overflow: "hidden",
    });

    this.shadowRoot.append(this._style, this._wrap);
  }

  connectedCallback() {
    // Opacité gérée par le CSS global (interdit dans le constructor)
    this.style.opacity = "var(--neon-bg-opacity, 0.5)";
    this._readAllAttributes();
    this._render();
  }

  attributeChangedCallback(name, oldVal, newVal) {
    if (oldVal === newVal) return;
    this._readOne(name, newVal);
    this._render();
  }

  _readAllAttributes() {
    for (const attr of this.attributes) {
      this._readOne(attr.name, attr.value);
    }
  }

  _readOne(name, value) {
    switch (name) {
      case "duration":
        this._cfg.duration = Number(value) || 15;
        break;
      case "mask-neon":
        this._cfg.maskNeon = value === "true";
        break;
      case "paused":
        this._cfg.paused = this.hasAttribute("paused");
        break;
      case "z-index":
        this._cfg.zIndex = Number(value) || 0;
        break;
      case "offset-y":  
        this._cfg.offsetY = Number(value) || 0;
        break;
      case "scale":
        this._cfg.scale = Number(value) || 1;
        break;
    }
  }

  _render() {
    const { duration, maskNeon, paused, zIndex, offsetY, scale } = this._cfg;

    this._wrap.style.zIndex = zIndex;
    this._wrap.style.transform = `translateY(${offsetY}px) scale(${scale})`;

    this._style.textContent = `
      :host { display: block; }
      svg[data-no-anim] .neon { animation: none !important; }
      @media (prefers-reduced-motion: reduce) {
        .neon { animation: none !important; }
      }
    `;

    this._wrap.innerHTML = `
<svg viewBox="0 0 1000 1000" xmlns="http://www.w3.org/2000/svg"
     style="width:100%;height:100%;overflow:visible"
     ${paused ? 'data-no-anim' : ''}>
  <defs>
    <mask id="cross-gaps" maskUnits="userSpaceOnUse">
      <rect width="1000" height="1000" fill="white"/>
      <rect x="0" y="465" width="1000" height="70" fill="black"/>
      <rect x="465" y="0" width="70" height="1000" fill="black"/>
    </mask>

    <mask id="outer-mask" maskUnits="userSpaceOnUse">
      <rect width="1000" height="1000" fill="white"/>
      <rect x="0" y="465" width="1000" height="70" fill="black"/>
      <rect x="465" y="0" width="70" height="1000" fill="black"/>
      <rect x="0" y="500" width="500" height="500" fill="black"/>
    </mask>

    <filter id="glow" filterUnits="userSpaceOnUse"
            x="-300" y="-300" width="1600" height="1600">
      <feGaussianBlur stdDeviation="40" result="halo"/>
      <feMerge>
        <feMergeNode in="halo"/>
        <feMergeNode in="SourceGraphic"/>
      </feMerge>
    </filter>

    <style>
      .outer { stroke:#a4a4a4; fill:none; stroke-width:80; mask:url(#outer-mask); }
      .inner { stroke:#0270be; fill:none; stroke-width:80; mask:url(#cross-gaps); }
      .stem  { fill:#0270be; }
      .dot   { fill:#fe0000; }
      .neon {
        fill:none;
        stroke-linecap:round;
        stroke-linejoin:round;
        filter:url(#glow);
        stroke-dasharray:200 1000;
        animation: dash ${duration}s linear infinite;
      }
      .neon.outer { stroke:#ff3ad5; stroke-width:60; }
      .neon.inner { stroke:#00c8ff; stroke-width:60; }
      .neon.stem  { stroke:#00c8ff; stroke-width:35; }
      .neon.dot   { stroke:#ff4d4d; stroke-width:35; }

      @keyframes dash { to { stroke-dashoffset:-1200; } }
    </style>
  </defs>

  <g class="neon-group" ${maskNeon ? "mask='url(#cross-gaps)'" : ''}>
    <circle class="neon outer" cx="500" cy="500" r="440"/>
    <circle class="neon inner" cx="500" cy="500" r="250"/>
    <rect class="neon stem" x="237" y="560" width="30" height="450"/>
    <circle class="neon dot"  cx="500" cy="500" r="80"/>
  </g>

  <circle class="outer" cx="500" cy="500" r="440"/>
  <circle class="inner" cx="500" cy="500" r="250"/>
  <rect class="stem" x="212" y="535" width="80" height="500"/>
  <circle class="dot" cx="500" cy="500" r="100"/>
</svg>`;
  }
}

if (!customElements.get("neon-logo-bg")) {
  customElements.define("neon-logo-bg", NeonLogoBg);
}


//-----------------------------------------------------------
// Auto‑injection du logo en fond
//-----------------------------------------------------------
document.addEventListener("DOMContentLoaded", () => {
  if (!document.querySelector("neon-logo-bg")) {
    const bg = document.createElement("neon-logo-bg");
    bg.duration = "15";
    bg.setAttribute("mask-neon", "false");
    bg.setAttribute("z-index", "0");
    bg.setAttribute("offset-y", "-15");
    bg.setAttribute("scale", "0.95");
    //bg.setAttribute("paused", "");
    document.body.prepend(bg);
  }
});