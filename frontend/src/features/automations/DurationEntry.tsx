import {useState} from 'react';

import {Button} from '@/components/ui/button.tsx';

import {Entry} from './Entry.tsx';
import {
  durationSeconds,
  formatDuration,
  unitOf,
  type Duration,
} from './format.ts';

/** Preset lengths to pick from, and a field for any other length. */
export function DurationEntry({
  presets,
  maxSeconds,
  current,
  onPick,
}: {
  presets: Duration[];
  /** The longest duration allowed. Without it any length goes. */
  maxSeconds?: number;
  current: Duration | undefined;
  onPick: (length: Duration) => void;
}) {
  const [unit, setUnit] = useState(unitOf(current ?? presets[0]));
  return (
    <div className="flex flex-col gap-2">
      <div className="grid grid-cols-3 gap-1">
        {presets.map(preset => (
          <Button
            key={preset}
            size="sm"
            variant={preset === current ? 'secondary' : 'outline'}
            onClick={() => onPick(preset)}
          >
            {formatDuration(preset)}
          </Button>
        ))}
      </div>
      <Entry
        type="number"
        initial={current ? current.slice(0, -1) : ''}
        suffix={
          <select
            aria-label="Unit"
            className="h-7 rounded-md border bg-background px-1"
            value={unit}
            onChange={event => setUnit(event.target.value)}
          >
            <option value="s">secs</option>
            <option value="m">mins</option>
            <option value="h">hrs</option>
          </select>
        }
        check={text => {
          const seconds = durationSeconds(`${text}${unit}`);
          if (seconds === undefined) return 'Enter a whole number above 0.';
          if (maxSeconds !== undefined && seconds > maxSeconds) {
            const max = formatDuration(`${maxSeconds}s`);
            return `Enter a duration up to ${max}.`;
          }
          return undefined;
        }}
        onDone={text => onPick(`${text}${unit}`)}
      />
    </div>
  );
}
