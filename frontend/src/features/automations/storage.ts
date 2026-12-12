import {fromRule} from './draft.ts';
import type {Automation, RuleDocument} from './format.ts';
import {DEMO_PHRASEBOOK, type Phrasebook} from './phrasebook.ts';
import {tokens} from './sentence.ts';

/** The automations, and the phrasebook their rules are read with. */
export interface Loaded {
  doc: RuleDocument;
  phrasebook: Phrasebook;
}

/**
 * Where automations live. The hook awaits every call, whichever build it is.
 */
export interface RuleStorage {
  /** What to start with, or null when it has to be loaded first. */
  initial(): Loaded | null;
  load(): Promise<Loaded>;
  /** Creates or replaces one automation. */
  put(automation: Automation): Promise<void>;
  /** Creates one automation. Rejects when the id is already taken. */
  create(automation: Automation): Promise<void>;
  remove(id: string): Promise<void>;
}

const STORAGE_KEY = 'mitty-automations';

export const SAMPLE: RuleDocument = {
  version: 1,
  automations: [
    {
      id: 'water-fern',
      name: 'Water fern',
      rules: [
        {
          id: 'r1',
          kind: 'when',
          trigger: {every: '30m'},
          onlyIf: {reading: 'fern-soil', below: 30},
          do: [{part: 'plant-pump', value: 'on', for: '10s'}],
        },
        {
          id: 'r2',
          kind: 'never',
          part: 'plant-pump',
          value: 'on',
          while: {reading: 'tank', below: 15},
        },
        {
          id: 'r3',
          kind: 'alert',
          message: 'Refill the plant tank',
          while: {reading: 'tank', below: 15},
        },
      ],
    },
  ],
};

/**
 * The stored document, or the sample when there is none this editor can read.
 */
export function load(stored: string | null): RuleDocument {
  try {
    const doc = JSON.parse(stored ?? 'null') as RuleDocument | null;
    if (doc?.version === 1) {
      // Reading every rule throws on a document the page could not show.
      for (const automation of doc.automations) {
        automation.rules.forEach(rule =>
          tokens(fromRule(rule), DEMO_PHRASEBOOK),
        );
      }
      return doc;
    }
  } catch {
    // Falls through to the sample.
  }
  return SAMPLE;
}

function read(): RuleDocument {
  try {
    return load(localStorage.getItem(STORAGE_KEY));
  } catch {
    return SAMPLE;
  }
}

const readLoaded = (): Loaded => ({doc: read(), phrasebook: DEMO_PHRASEBOOK});

function write(change: (automations: Automation[]) => Automation[]) {
  const doc = read();
  try {
    const next = {...doc, automations: change(doc.automations)};
    localStorage.setItem(STORAGE_KEY, JSON.stringify(next));
  } catch {
    // Without storage, changes last until the page reloads.
  }
}

/** The list with `item` in place of the entry with its id, or added last. */
export function upsert<T extends {id: string}>(list: T[], item: T): T[] {
  return list.some(entry => entry.id === item.id)
    ? list.map(entry => (entry.id === item.id ? item : entry))
    : [...list, item];
}

const put = async (automation: Automation) =>
  write(automations => upsert(automations, automation));

/**
 * The demo build's storage: this browser's localStorage, starting from the
 * sample automation.
 */
export const localRules: RuleStorage = {
  initial: readLoaded,
  load: async () => readLoaded(),
  put,
  create: put,
  remove: async id =>
    write(automations => automations.filter(a => a.id !== id)),
};
