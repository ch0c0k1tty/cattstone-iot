import {useState} from 'react';
import {ChevronDown, ChevronRight, ShieldCheck} from 'lucide-react';

import {Render} from '@/components/Render.tsx';
import {StatusDot} from '@/components/StatusDot.tsx';
import {Button} from '@/components/ui/button.tsx';
import {Card, CardContent} from '@/components/ui/card.tsx';
import {cn} from '@/lib/utils.ts';

import type {Node, Part, PartsSnapshot, Socket} from './types.ts';

/** The hub and its nodes. Picking a node shows its sockets. */
export function Network({data}: {data: PartsSnapshot}) {
  const [selected, setSelected] = useState<string | null>(null);
  const node = data.nodes.find(n => n.id === selected);
  return (
    <Card>
      <CardContent className="space-y-4">
        <div className="flex flex-wrap items-center gap-2 sm:gap-5">
          <div className="inline-flex items-center gap-3">
            <Render name="hub-on" size="md" />
            <span className="font-medium">{data.hub.name}</span>
            <StatusDot status={data.hub.status} />
          </div>
          {data.nodes.map(n => {
            const open = selected === n.id;
            const Chevron = open ? ChevronDown : ChevronRight;
            return (
              <Button
                key={n.id}
                size="sm"
                variant={open ? 'secondary' : 'ghost'}
                className="h-auto py-1"
                onClick={() => setSelected(open ? null : n.id)}
                aria-expanded={open}
              >
                <Render name="bud-on" size="md" />
                {n.name}
                <StatusDot status={n.status} />
                <Chevron className="size-3" />
              </Button>
            );
          })}
        </div>
        {node && <NodeDetails node={node} parts={data.parts} />}
      </CardContent>
    </Card>
  );
}

function NodeDetails({node, parts}: {node: Node; parts: Part[]}) {
  return (
    <div
      className={cn(
        'grid gap-5 rounded-lg border bg-muted/30 p-4',
        'md:grid-cols-[minmax(0,3fr)_minmax(220px,1fr)]',
      )}
    >
      <div className="grid grid-cols-2 gap-2 sm:grid-cols-3 lg:grid-cols-4">
        {node.sockets.map(socket => (
          <SocketCard
            key={socket.id}
            socket={socket}
            part={parts.find(p => p.id === socket.partId)}
          />
        ))}
      </div>
      <div>
        <div className="flex items-center gap-2 text-sm font-semibold">
          <ShieldCheck className="size-4" />
          Node safety behavior
        </div>
        {node.fallbackActions.length ? (
          <ul
            className={cn(
              'mt-2 list-inside list-disc space-y-1',
              'text-xs text-muted-foreground',
            )}
          >
            {node.fallbackActions.map((action, i) => (
              <li key={i}>{action}</li>
            ))}
          </ul>
        ) : (
          <p className="mt-2 text-xs text-muted-foreground">
            No fallback actions reported.
          </p>
        )}
      </div>
    </div>
  );
}

function SocketCard({socket, part}: {socket: Socket; part?: Part}) {
  return (
    <div
      className={cn(
        'min-h-24 rounded-lg border p-3',
        part ? 'bg-background' : 'border-dashed',
      )}
    >
      <div className="text-xs text-muted-foreground">{socket.label}</div>
      <div className="mt-2 text-sm font-medium">{part?.name ?? 'Empty'}</div>
      {part && <StatusDot status={part.status} />}
    </div>
  );
}
