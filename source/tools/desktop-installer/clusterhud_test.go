package main

import (
	"bytes"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"testing"
	"testing/fstest"
)

// Runs a clusterhud script with the home in a temporary folder.
func runClusterHUD(t *testing.T, home string, script []byte) string {
	t.Helper()
	script = bytes.ReplaceAll(script, []byte(clusterHUDHome), []byte(home))
	cmd := exec.Command("sh", "-s")
	cmd.Stdin = bytes.NewReader(script)
	cmd.Env = append(os.Environ(), "CHS_SHM_DIR="+t.TempDir())
	out, err := cmd.CombinedOutput()
	if err != nil {
		t.Fatalf("%v\n%s", err, out)
	}
	return strings.TrimSpace(string(out))
}

func readTrim(t *testing.T, path string) string {
	t.Helper()
	data, err := os.ReadFile(path)
	if err != nil {
		t.Fatal(err)
	}
	return strings.TrimSpace(string(data))
}

func TestClusterHUDInstallNeverDowngradesAndUninstallTakesOnlyItsOwn(t *testing.T) {
	base := t.TempDir()
	home, pkg := filepath.Join(base, "home"), filepath.Join(base, "pkg")
	if err := os.MkdirAll(pkg, 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(pkg, "libclusterhud-svc.so"), []byte("ours"), 0o644); err != nil {
		t.Fatal(err)
	}
	install := func() string { return runClusterHUD(t, home, clusterHUDInstallScript(pkg, "0.5.4")) }
	uninstall := func() string { return runClusterHUD(t, home, clusterHUDUninstallScript()) }
	write := func(name, text string) {
		if err := os.MkdirAll(filepath.Dir(filepath.Join(home, name)), 0o755); err != nil {
			t.Fatal(err)
		}
		if err := os.WriteFile(filepath.Join(home, name), []byte(text), 0o644); err != nil {
			t.Fatal(err)
		}
	}

	// Alone: installed, reinstalled, removed with its home.
	if got := install(); got != "installed 0.5.4" || readTrim(t, filepath.Join(home, "users", "shiftdeck")) != "0.5.4" {
		t.Fatal(got)
	}
	if got := install(); got != "kept 0.5.4" || readTrim(t, filepath.Join(home, "users", "shiftdeck")) != "0.5.4" {
		t.Fatal(got)
	}
	if got := uninstall(); got != "removed" {
		t.Fatal(got)
	}
	if _, err := os.Stat(home); !os.IsNotExist(err) {
		t.Fatal("home left behind")
	}

	// A newer service from another app stays, and stays when ShiftDeck is removed.
	write("version", "0.6.0\n")
	write("libclusterhud-svc.so", "theirs")
	write("users/carplay", "")
	if got := install(); got != "kept 0.6.0" || readTrim(t, filepath.Join(home, "libclusterhud-svc.so")) != "theirs" {
		t.Fatal(got)
	}
	if got := uninstall(); got != "shared" || readTrim(t, filepath.Join(home, "libclusterhud-svc.so")) != "theirs" {
		t.Fatal(got)
	}

	// An older one is replaced; with another app registered, removing ShiftDeck leaves it.
	write("version", "0.5.0\n")
	if got := install(); got != "installed 0.5.4" || readTrim(t, filepath.Join(home, "libclusterhud-svc.so")) != "ours" {
		t.Fatal(got)
	}
	if got := uninstall(); got != "shared" {
		t.Fatal(got)
	}

	// Not ours, no other app registered: still left alone.
	if err := os.Remove(filepath.Join(home, "users", "carplay")); err != nil {
		t.Fatal(err)
	}
	write("version", "1.0.0\n")
	if got := install(); got != "kept 1.0.0" {
		t.Fatal(got)
	}
	if got := uninstall(); got != "foreign" {
		t.Fatal(got)
	}
	if _, err := os.Stat(filepath.Join(home, "libclusterhud-svc.so")); err != nil {
		t.Fatal("removed a service another installer put in")
	}
	if got := uninstall(); got != "none" {
		t.Fatal(got)
	}

	// An unreadable installed version counts as older.
	write("version", "garbage\n")
	if got := install(); got != "installed 0.5.4" {
		t.Fatal(got)
	}
}

func TestBundledClusterHUDNeedsAllFiles(t *testing.T) {
	files := fstest.MapFS{
		"payload/clusterhud/libclusterhud-svc.so": {Data: []byte("svc")},
		"payload/clusterhud/libclusterhud.so":     {Data: []byte("client")},
		"payload/clusterhud/clusterhud.version":   {Data: []byte("0.5.4\n")},
	}
	p, err := bundledClusterHUD(files)
	if err != nil || p.version != "0.5.4" || string(p.client) != "client" {
		t.Fatal(p, err)
	}
	if got := clusterHUDPluginFiles(p)["ShiftDeck"]["libclusterhud.so"]; string(got) != "client" {
		t.Fatal("client library not placed in the ShiftDeck folder")
	}
	files["payload/clusterhud/clusterhud.version"] = &fstest.MapFile{Data: []byte("0.5\n")}
	if _, err := bundledClusterHUD(files); err == nil {
		t.Fatal("accepted a version that is not major.minor.patch")
	}
	delete(files, "payload/clusterhud/libclusterhud.so")
	if _, err := bundledClusterHUD(files); err == nil {
		t.Fatal("accepted a payload without the client library")
	}
}

func TestClusterHUDOptionNeedsShiftDeck(t *testing.T) {
	for _, in := range []request{
		{Apps: []string{"BoostDeck"}, ClusterHUD: true},
		{Apps: []string{"ShiftDeck"}, ClusterHUD: true, Uninstall: true},
		{Apps: []string{"ShiftDeck"}, ClusterHUD: true, Fullscreen: true},
	} {
		if got := perform(in); got.State != "" || !strings.Contains(got.Message, "ShiftDeck") {
			t.Fatal(in, got)
		}
	}
}
