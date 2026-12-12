import {Droplets, Gauge, Lightbulb, Plug, Thermometer} from 'lucide-react';

import type {Part} from './types.ts';

export function PartIcon({part}: {part: Part}) {
  const name = `${part.type} ${part.name}`.toLowerCase();
  const I = name.includes('pump')
    ? Droplets
    : name.includes('light')
      ? Lightbulb
      : name.includes('temper') || name.includes('air')
        ? Thermometer
        : name.includes('moist')
          ? Gauge
          : Plug;
  return (
    <div
      className={`grid size-11 shrink-0 place-items-center rounded-xl border ${part.kind === 'sensor' ? 'bg-emerald-500/10 text-emerald-700 dark:text-emerald-300' : 'bg-blue-500/10 text-blue-700 dark:text-blue-300'}`}
    >
      <I className="size-5" />
    </div>
  );
}
