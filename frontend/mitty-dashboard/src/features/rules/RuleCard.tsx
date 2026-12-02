import {Trash2} from 'lucide-react';
import {cn} from 'cn';

import {Button} from '@/components/ui/button.tsx';
import {Card} from '@/components/ui/card.tsx';
import {
  Popover,
  PopoverContent,
  PopoverTrigger,
} from '@/components/ui/popover.tsx';

import {setGap, type Draft} from './draft.ts';
import {GapMenu} from './GapMenu.tsx';
import {openerKey, tokens, type Token} from './sentence.ts';

const STYLES: Record<Token['style'], string> = {
  keyword: 'font-medium text-primary',
  word: '',
  punct: '',
  choice: 'underline decoration-dotted underline-offset-4',
  part: 'rounded-md border bg-muted px-1.5 font-medium',
  value: 'font-medium underline underline-offset-4',
  hole: 'rounded-md border border-dashed px-1.5 text-muted-foreground',
};

/** A rule's sentence. Given onChange, each token that opens a menu is a button. */
export function Sentence({
  draft,
  open,
  onOpen,
  onChange,
}: {
  draft: Draft;
  open?: string | null;
  onOpen?: (key: string | null) => void;
  onChange?: (draft: Draft) => void;
}) {
  return (
    <span className="text-sm leading-8">
      {tokens(draft).map((token, i) => {
        const space = token.style === 'punct' || i === 0 ? '' : ' ';
        const style = STYLES[token.style];
        if (!token.open || !onOpen || !onChange) {
          return (
            <span key={i}>
              {space}
              <span className={style}>{token.text}</span>
            </span>
          );
        }
        const key = openerKey(token.open);
        return (
          <span key={i}>
            {space}
            <Popover
              open={open === key}
              onOpenChange={isOpen => onOpen(isOpen ? key : null)}
            >
              <PopoverTrigger
                className={cn(
                  style,
                  'cursor-pointer rounded-md hover:bg-accent focus-visible:outline-2 focus-visible:outline-ring',
                )}
              >
                {token.text}
              </PopoverTrigger>
              <PopoverContent align="start" className="w-64 gap-1">
                <GapMenu draft={draft} open={token.open} onChange={onChange} />
              </PopoverContent>
            </Popover>
          </span>
        );
      })}
    </span>
  );
}

export function RuleCard({
  draft,
  unsaved,
  open,
  onOpen,
  onChange,
  onDiscard,
  onDelete,
}: {
  draft: Draft;
  unsaved: boolean;
  open: string | null;
  onOpen: (key: string | null) => void;
  onChange: (draft: Draft) => void;
  onDiscard: () => void;
  onDelete: () => void;
}) {
  const {shape, values} = draft;
  return (
    <Card
      className={cn(
        'flex-row flex-wrap items-center justify-between gap-2 px-4',
        unsaved && 'border border-dashed ring-0',
        values.verb === 'never' && 'bg-amber-50 dark:bg-amber-950/30',
      )}
    >
      <Sentence draft={draft} open={open} onOpen={onOpen} onChange={onChange} />
      <div className="flex gap-1">
        {shape !== 'while' && values.onlyIf === undefined && (
          <Button
            variant="ghost"
            size="sm"
            onClick={() => onChange(setGap(draft, 'onlyIf', null))}
          >
            + but only if …
          </Button>
        )}
        {unsaved ? (
          <Button variant="ghost" size="sm" onClick={onDiscard}>
            Discard
          </Button>
        ) : (
          <Button
            variant="ghost"
            size="icon-sm"
            aria-label="Delete rule"
            onClick={onDelete}
          >
            <Trash2 />
          </Button>
        )}
      </div>
    </Card>
  );
}
