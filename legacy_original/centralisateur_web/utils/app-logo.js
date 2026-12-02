// app-logo.js — composant logo minimal, statique, réutilisable

class AppLogo extends HTMLElement {
  static get observedAttributes() { return ["size"]; }

  constructor() {
    super();
    this.attachShadow({ mode: "open" });

    const size = this.getAttribute("size") || "60";

    this.shadowRoot.innerHTML = `
      <style>
        :host {
          display: inline-block;
          width: ${size}px;
          height: ${size}px;
        }
        svg {
          width: 100%;
          height: 100%;
        }
      </style>

      <svg viewBox="0 0 1000 1000" role="img" aria-label="Logo Prestatir">
        <defs>
          <mask id="cross-gaps">
            <rect width="1000" height="1000" fill="white"/>
            <rect x="0" y="465" width="1000" height="70" fill="black"/>
            <rect x="465" y="0" width="70" height="1000" fill="black"/>
          </mask>

          <mask id="outer-mask">
            <rect width="1000" height="1000" fill="white"/>
            <rect x="0" y="465" width="1000" height="70" fill="black"/>
            <rect x="465" y="0" width="70" height="1000" fill="black"/>
            <rect x="0" y="500" width="500" height="500" fill="black"/>
          </mask>
        </defs>

        <circle cx="500" cy="500" r="440"
          fill="none" stroke="#a4a4a4" stroke-width="80"
          mask="url(#outer-mask)"/>

        <circle cx="500" cy="500" r="250"
          fill="none" stroke="#0270be" stroke-width="80"
          mask="url(#cross-gaps)"/>

        <rect x="212" y="535" width="80" height="500"
          fill="#0270be"/>

        <circle cx="500" cy="500" r="100" fill="#fe0000"/>
      </svg>
    `;
  }

  attributeChangedCallback(name, oldVal, newVal) {
    if (name === "size") {
      this.style.width  = `${newVal}px`;
      this.style.height = `${newVal}px`;
    }
  }
}

customElements.define("app-logo", AppLogo);