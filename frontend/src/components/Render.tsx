import {cn} from '@/lib/utils.ts';

const RENDERS = import.meta.glob('../assets/renders/*.svg', {
  eager: true,
  query: '?url',
  import: 'default',
}) as Record<string, string>;

const SIZES = {
  md: 'size-12',
  lg: 'size-16',
};

/** An illustration from `assets/renders`, such as `hub-on` or `bud-off`. */
export function Render({
  name,
  size = 'lg',
}: {
  name: string;
  size?: keyof typeof SIZES;
}) {
  const src = RENDERS[`../assets/renders/${name}.svg`];
  const className = cn('block shrink-0', SIZES[size]);
  return src ? (
    <img className={className} src={src} alt="" />
  ) : (
    <span className={className} />
  );
}
