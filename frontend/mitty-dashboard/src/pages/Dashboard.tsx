import { useEffect, useState } from "react";
import { Button } from "@/components/ui/button";
import { Card, CardContent, CardHeader, CardTitle } from "@/components/ui/card";
import { Render } from "@/lib/renders";
import { getHubToken, HubAuthError, notifyHubAuthLost } from "@/features/hub/token";
import { HUB_MODE } from "@/features/hub/token";

type HealthStatus = "ok" | "error" | "unknown";

export function Dashboard() {
  const [healthStatus, setHealthStatus] = useState<HealthStatus>("unknown");
  const [loading, setLoading] = useState(true);
  const [testLoading, setTestLoading] = useState(false);
  const [testError, setTestError] = useState<string | null>(null);

  // Poll health status
  useEffect(() => {
    if (!HUB_MODE) return;

    async function checkHealth() {
      try {
        const response = await fetch("/health");
        if (response.ok) {
          const data = (await response.json()) as { status: string };
          setHealthStatus(data.status === "ok" ? "ok" : "error");
        } else {
          setHealthStatus("error");
        }
      } catch {
        setHealthStatus("error");
      } finally {
        setLoading(false);
      }
    }

    checkHealth();
    const interval = setInterval(checkHealth, 5000);
    return () => clearInterval(interval);
  }, []);

  async function runTestAction() {
    setTestLoading(true);
    setTestError(null);
    try {
      const token = getHubToken();
      if (!token) {
        notifyHubAuthLost();
        throw new HubAuthError();
      }

      const response = await fetch("/api/v1/actions/123456/run", {
        method: "POST",
        headers: {
          Authorization: `Bearer ${token}`,
          "Content-Type": "application/json",
        },
      });

      if (response.status === 401) {
        notifyHubAuthLost();
        throw new HubAuthError();
      }

      if (!response.ok) {
        const data = (await response.json()) as { message?: string };
        throw new Error(
          data.message || `API returned error ${response.status}`
        );
      }

      setTestError(null);
    } catch (error) {
      const message =
        error instanceof HubAuthError
          ? error.message
          : error instanceof Error
            ? error.message
            : "Unknown error";
      setTestError(message);
    } finally {
      setTestLoading(false);
    }
  }

  return (
    <div className="space-y-6">
      <div>
        <h1 className="text-3xl font-semibold tracking-tight">Dashboard</h1>
        <p className="text-muted-foreground">
          Monitor your space, builds, and sensor readings.
        </p>
      </div>

      <div className="grid gap-6">
        {/* Hub Status Indicator */}
        <div
          className={`flex items-center gap-3 rounded-lg border px-4 py-3 ${
            healthStatus === "ok"
              ? "bg-primary text-primary-foreground"
              : healthStatus === "error"
                ? "bg-destructive/10 text-destructive border-destructive/20"
                : "bg-muted text-muted-foreground"
          }`}
        >
          <div className="size-12 flex-shrink-0">
            <Render
              name={
                healthStatus === "ok"
                  ? "hub-on"
                  : "hub-off"
              }
            />
          </div>
          <div>
            <div className="text-sm font-medium">
              {loading
                ? "Checking..."
                : healthStatus === "ok"
                  ? "Hub is online"
                  : healthStatus === "error"
                    ? "Hub is offline"
                    : "Status unknown"}
            </div>
            <div className="text-xs opacity-75">
              {healthStatus === "ok"
                ? "Connected and healthy"
                : healthStatus === "error"
                  ? "Cannot reach hub"
                  : "Initializing..."}
            </div>
          </div>
        </div>

        {/* Test Action Button */}
        {HUB_MODE && (
          <Card>
            <CardHeader>
              <CardTitle>Demo Action Test</CardTitle>
            </CardHeader>
            <CardContent className="space-y-4">
              <p className="text-sm text-muted-foreground">
                Test calling the demo action endpoint.
              </p>
              <div className="flex items-center gap-2">
                <Button
                  onClick={() => void runTestAction()}
                  disabled={testLoading}
                >
                  {testLoading ? "Running..." : "Run Action"}
                </Button>
              </div>
              {testError && (
                <div className="rounded-lg bg-destructive/10 p-3 text-sm text-destructive">
                  {testError}
                </div>
              )}
            </CardContent>
          </Card>
        )}
      </div>
    </div>
  );
}
