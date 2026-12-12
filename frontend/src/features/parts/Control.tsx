import {useState} from 'react';

import {Button} from '@/components/ui/button.tsx';
import {Input} from '@/components/ui/input.tsx';
import {
  Select,
  SelectContent,
  SelectItem,
  SelectTrigger,
  SelectValue,
} from '@/components/ui/select.tsx';

import {present} from './readings.ts';
import type {Metric, Part, ReadingValue} from './types.ts';

export function Control({
  part,
  metric,
  disabled,
  commit,
}: {
  part: Part;
  metric: Metric;
  disabled: boolean;
  commit: (
    partId: string,
    metricId: string,
    value: ReadingValue,
  ) => Promise<void>;
}) {
  const [draft, setDraft] = useState(String(metric.value ?? metric.min ?? 0));
  if (!metric.writable)
    return (
      <span className="font-mono text-sm tabular-nums">
        {present(metric.value, metric.unit)}
      </span>
    );
  if (metric.options?.length)
    return (
      <Select
        value={String(metric.value ?? '')}
        disabled={disabled}
        onValueChange={value => {
          void commit(part.id, metric.id, value);
        }}
      >
        <SelectTrigger
          size="sm"
          className="h-8 w-28"
          aria-label={`Set ${part.name}: ${metric.label}`}
        >
          <SelectValue placeholder="Choose" />
        </SelectTrigger>
        <SelectContent>
          {metric.options.map(option => (
            <SelectItem key={option.value} value={option.value}>
              {option.label}
            </SelectItem>
          ))}
        </SelectContent>
      </Select>
    );
  return (
    <form
      className="flex items-center gap-1"
      onSubmit={event => {
        event.preventDefault();
        const number = Number(draft);
        if (
          !Number.isFinite(number) ||
          (metric.min !== undefined && number < metric.min) ||
          (metric.max !== undefined && number > metric.max)
        )
          return;
        void commit(part.id, metric.id, number);
      }}
    >
      <Input
        type="number"
        className="h-8 w-20"
        aria-label={`Set ${part.name}: ${metric.label}`}
        min={metric.min}
        max={metric.max}
        value={draft}
        onChange={e => setDraft(e.target.value)}
        disabled={disabled}
      />
      {metric.unit && (
        <span className="text-xs text-muted-foreground">{metric.unit}</span>
      )}
      <Button size="sm" variant="outline" type="submit" disabled={disabled}>
        Set
      </Button>
    </form>
  );
}
