import {Button} from '@/components/ui/button.tsx';

interface Choice {
  label: string;
  /** Whether the gap holds this choice now. */
  current?: boolean;
  pick: () => void;
}

/** A list of choices, with the gap's current one highlighted. */
export function Choices({list}: {list: Choice[]}) {
  return (
    <div className="flex flex-col">
      {list.map(choice => (
        <Button
          key={choice.label}
          variant={choice.current ? 'secondary' : 'ghost'}
          className="justify-start"
          onClick={choice.pick}
        >
          {choice.label}
        </Button>
      ))}
    </div>
  );
}
