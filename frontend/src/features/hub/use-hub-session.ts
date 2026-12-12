import {useCallback, useEffect, useState} from 'react';
import {clearHubToken, getHubToken, HUB_MODE, onHubAuthLost} from './token.ts';

/**
 * Tracks whether the dashboard has a hub token. Outside hub mode (demo data) it
 * is always signed in.
 */
export function useHubSession() {
  const [signedIn, setSignedIn] = useState(
    () => !HUB_MODE || Boolean(getHubToken()),
  );

  useEffect(() => onHubAuthLost(() => setSignedIn(false)), []);

  const signOut = useCallback(() => {
    clearHubToken();
    setSignedIn(false);
  }, []);

  return {signedIn, setSignedIn, signOut};
}
