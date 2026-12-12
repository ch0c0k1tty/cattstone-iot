import {
  Droplets,
  Gauge,
  Lightbulb,
  Plug,
  Thermometer,
  type LucideIcon,
} from 'lucide-react';

import {cn} from '@/lib/utils.ts';

import type {Part, PartKind} from './types.ts';

/** The first entry whose word appears in the part's type or name wins. */
const ICONS: Array<{words: string[]; icon: LucideIcon}> = [
  {words: ['pump'], icon: Droplets},
  {words: ['light'], icon: Lightbulb},
  {words: ['temper', 'air'], icon: Thermometer},
  {words: ['moist'], icon: Gauge},
];

const COLORS: Record<PartKind, string> = {
  sensor: 'bg-emerald-500/10 text-emerald-700 dark:text-emerald-300',
  actor: 'bg-blue-500/10 text-blue-700 dark:text-blue-300',
};

export function PartIcon({part}: {part: Part}) {
  const name = `${part.type} ${part.name}`.toLowerCase();
  const Icon =
    ICONS.find(({words}) => words.some(word => name.includes(word)))?.icon ??
    Plug;
  return (
    <div
      className={cn(
        'grid size-11 shrink-0 place-items-center rounded-xl border',
        COLORS[part.kind],
      )}
    >
      <Icon className="size-5" />
    </div>
  );
}
