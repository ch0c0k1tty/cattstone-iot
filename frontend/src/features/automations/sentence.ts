import type {Draft, GapName, Values} from './draft.ts';
import {formatDuration} from './format.ts';
import {control, reading, type Phrasebook} from './phrasebook.ts';

type MenuKind =
  | 'verb'
  | 'condition'
  | 'op'
  | 'number'
  | 'part'
  | 'value'
  | 'command'
  | 'duration'
  | 'time'
  | 'message';

/** The menu a token opens, and the gap that menu fills. */
export interface Opener {
  gap: GapName;
  menu: MenuKind;
}

export interface Token {
  text: string;
  style: 'keyword' | 'word' | 'punct' | 'choice' | 'part' | 'value' | 'hole';
  open?: Opener;
}

interface Gap {
  gap: GapName;
  /** What the gap reads while it is empty. */
  prompt: string;
}

const keyword = (text: string): Token => ({text, style: 'keyword'});
const word = (text: string): Token => ({text, style: 'word'});
const punct = (text: string): Token => ({text, style: 'punct'});

type Verb = NonNullable<Values['verb']>;
const VERBS: Record<Verb, string> = {
  keep: 'keep',
  never: 'never let',
  alert: 'keep alert',
};
/** What follows each rule verb in a While rule. */
const AFTER_VERB: Record<Verb, (Token | Gap)[]> = {
  keep: [{gap: 'target', prompt: 'something'}],
  never: [{gap: 'target', prompt: 'this happen'}],
  alert: [{gap: 'message', prompt: 'a message'}, word('on')],
};

/** Each rule verb as it reads before anything follows it is filled. */
export const VERB_CHOICES = (Object.keys(VERBS) as Verb[]).map(verb => ({
  verb,
  label: [
    VERBS[verb],
    ...AFTER_VERB[verb].map(p => ('gap' in p ? p.prompt : p.text)),
  ].join(' '),
}));

/** The sentence for a draft: its fixed words, and its gaps in reading order. */
function template({shape, values}: Draft): (Token | Gap)[] {
  if (shape === 'while') {
    return [
      keyword('While'),
      {gap: 'condition', prompt: 'this is true'},
      punct(','),
      {gap: 'verb', prompt: 'keep something this way'},
      ...(values.verb ? AFTER_VERB[values.verb] : []),
      punct('.'),
    ];
  }
  return [
    ...(shape === 'every'
      ? [keyword('Every'), {gap: 'every' as const, prompt: 'so often'}]
      : [keyword('At'), {gap: 'at' as const, prompt: 'a certain time'}]),
    punct(','),
    {gap: 'command', prompt: 'do something'},
    ...(values.onlyIf === undefined
      ? []
      : [
          punct(','),
          word('but only if'),
          {gap: 'onlyIf' as const, prompt: 'this is true'},
        ]),
    punct('.'),
  ];
}

/** The menu an empty gap opens. */
const MENUS: Record<GapName, MenuKind> = {
  verb: 'verb',
  condition: 'condition',
  onlyIf: 'condition',
  target: 'part',
  message: 'message',
  every: 'duration',
  at: 'time',
  command: 'command',
};

const numbers = new Intl.NumberFormat('en-US');

/** Whether a gap names a control's value by its state or by its verb. */
export const wording = (gap: GapName, values: Values) =>
  gap === 'target' && values.verb !== 'never' ? 'state' : 'verb';

/** A filled gap's tokens, or undefined while the gap is empty. */
function filled(
  gap: GapName,
  values: Values,
  phrasebook: Phrasebook,
): Token[] | undefined {
  const token = (
    style: Token['style'],
    text: string,
    menu: MenuKind,
  ): Token => ({text, style, open: {gap, menu}});

  switch (gap) {
    case 'verb':
      return values.verb && [token('keyword', VERBS[values.verb], 'verb')];
    case 'condition':
    case 'onlyIf': {
      const condition = values[gap];
      const part = condition && reading(phrasebook, condition.reading);
      if (!condition || !part) return undefined;
      return [
        token('part', `${part.name} ${part.noun}`, 'condition'),
        token('choice', `is ${condition.op}`, 'op'),
        condition.number === undefined
          ? token('hole', 'a value', 'number')
          : token(
              'value',
              numbers.format(condition.number) + part.unit,
              'number',
            ),
      ];
    }
    case 'target':
    case 'command': {
      const chosen = values[gap];
      const part = chosen && control(phrasebook, chosen.part);
      if (!chosen || !part) return undefined;
      const name = token('part', part.name, 'part');
      const words = part.values[chosen.value]?.[wording(gap, values)] ?? '';
      const value = token('choice', words, 'value');
      if (gap === 'target') return [name, value];
      const length = values.command?.for;
      if (chosen.value === part.usual || length === undefined) {
        return [value, name];
      }
      return [
        value,
        name,
        word('for'),
        length === null
          ? token('hole', 'this long', 'duration')
          : token('value', formatDuration(length), 'duration'),
      ];
    }
    case 'message':
      return values.message === undefined
        ? undefined
        : [token('value', `“${values.message}”`, 'message')];
    case 'every':
      return values.every === undefined
        ? undefined
        : [token('value', formatDuration(values.every), 'duration')];
    case 'at':
      return values.at === undefined
        ? undefined
        : [token('value', values.at, 'time')];
  }
}

export function tokens(draft: Draft, phrasebook: Phrasebook): Token[] {
  return template(draft).flatMap(piece =>
    'gap' in piece
      ? (filled(piece.gap, draft.values, phrasebook) ?? [
          {
            text: piece.prompt,
            style: 'hole',
            open: {gap: piece.gap, menu: MENUS[piece.gap]},
          },
        ])
      : [piece],
  );
}

/** What to open next: the first empty spot in reading order. */
export const firstHole = (draft: Draft, phrasebook: Phrasebook) =>
  tokens(draft, phrasebook).find(token => token.style === 'hole')?.open;

export const openerKey = (open: Opener) => `${open.gap}:${open.menu}`;
