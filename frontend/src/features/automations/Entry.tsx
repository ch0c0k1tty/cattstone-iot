import {useState, type FormEvent, type ReactNode} from 'react';

import {Button} from '@/components/ui/button.tsx';
import {Input} from '@/components/ui/input.tsx';

/** A field with a Done button that only accepts what check allows. */
export function Entry({
  type,
  initial,
  placeholder,
  suffix,
  check,
  onDone,
}: {
  type: 'number' | 'time' | 'text';
  initial: string;
  placeholder?: string;
  suffix?: ReactNode;
  check: (text: string) => string | undefined;
  onDone: (text: string) => void;
}) {
  const [text, setText] = useState(initial);
  const [error, setError] = useState<string>();

  const submit = (event: FormEvent) => {
    event.preventDefault();
    const problem = check(text);
    if (problem) setError(problem);
    else onDone(text);
  };

  return (
    <form className="flex flex-col gap-2" onSubmit={submit}>
      <div className="flex items-center gap-2">
        <Input
          autoFocus
          type={type}
          value={text}
          placeholder={placeholder}
          aria-invalid={error !== undefined}
          onChange={event => setText(event.target.value)}
        />
        {suffix}
        <Button type="submit" size="sm">
          Done
        </Button>
      </div>
      {error && <p className="text-destructive">{error}</p>}
    </form>
  );
}
