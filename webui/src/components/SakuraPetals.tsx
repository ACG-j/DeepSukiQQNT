/** Sparse, GPU-composited drifting cherry blossom petals. Zero JS timers. */
export function SakuraPetals() {
  return (
    <div className="sakura-petals" aria-hidden="true">
      <span className="sakura-petal sakura-petal--1" />
      <span className="sakura-petal sakura-petal--2" />
      <span className="sakura-petal sakura-petal--3" />
      <span className="sakura-petal sakura-petal--4" />
      <span className="sakura-petal sakura-petal--5" />
      <span className="sakura-petal sakura-petal--6" />
    </div>
  );
}

export function SakuraEmblem({ size = 26 }: { size?: number }) {
  return (
    <svg width={size} height={size} viewBox="0 0 32 32" fill="none" aria-hidden="true">
      <g transform="translate(16 16)">
        {[0, 72, 144, 216, 288].map((angle) => (
          <path
            key={angle}
            transform={`rotate(${angle})`}
            d="M0 -13 C3.6 -10.8 5.2 -6.2 2.4 -2.2 L0 -0.4 L-2.4 -2.2 C-5.2 -6.2 -3.6 -10.8 0 -13 Z"
            fill="url(#suki-petal-grad)"
          />
        ))}
        <circle r="2.6" fill="#fff7fb" />
        <circle r="1.4" fill="#d94f90" />
      </g>
      <defs>
        <linearGradient id="suki-petal-grad" x1="0" y1="-13" x2="0" y2="0" gradientUnits="userSpaceOnUse">
          <stop offset="0%" stopColor="#ffc7df" />
          <stop offset="100%" stopColor="#df629d" />
        </linearGradient>
      </defs>
    </svg>
  );
}
