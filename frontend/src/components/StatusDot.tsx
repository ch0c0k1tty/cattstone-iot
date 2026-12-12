import {cn} from '@/lib/utils.ts';

type Status = 'online' | 'offline' | 'unknown';

const LOOKS: Record<Status, {label: string; dot: string}> = {
  online: {label: 'Online', dot: 'bg-emerald-500'},
  offline: {label: 'Offline', dot: 'bg-amber-500'},
  unknown: {label: 'Unknown', dot: 'border border-muted-foreground'},
};

/** A colored dot and a word saying whether something is connected. */
export function StatusDot({status}: {status: Status}) {
  const {label, dot} = LOOKS[status];
  return (
    <span
      className={cn(
        'inline-flex items-center gap-1.5',
        'text-xs text-muted-foreground',
      )}
    >
      <span className={cn('size-2 rounded-full', dot)} />
      {label}
    </span>
  );
}
