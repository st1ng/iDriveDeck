package main

import (
	"bytes"
	"errors"
	"fmt"
	"io/fs"
	"regexp"
	"strings"
)

// The clusterhud service (github.com/st1ng/clusterhud) lets ShiftDeck draw its gear, shift bar and RPM in the
// head-up display. It is optional and off by default: the installer puts it in only when asked, and only when
// the installer was built with it (stage-payload.py --clusterhud). The service is shared with other apps, such as
// CarPlay Advanced, so it follows clusterhud's install rule: a newer installed service is never replaced, the app
// registers itself in users/, and the service is removed only when no app is left in users/. ShiftDeck's own copy
// of the client library goes into the ShiftDeck plugin folder, so removing ShiftDeck removes it too.

const clusterHUDHome = "/var/opt/hmi/data/rw/clusterhud"
const clusterHUDApp = "shiftdeck"

var clusterHUDFiles = []string{"libclusterhud-svc.so", "libclusterhud.so", "clusterhud.version"}
var clusterHUDVersion = regexp.MustCompile(`^(0|[1-9][0-9]{0,8})\.(0|[1-9][0-9]{0,8})\.(0|[1-9][0-9]{0,8})$`)

type clusterHUDPayload struct {
	service, client []byte
	version         string
}

func bundledClusterHUD(files fs.FS) (clusterHUDPayload, error) {
	var p clusterHUDPayload
	data := map[string][]byte{}
	for _, name := range clusterHUDFiles {
		content, err := fs.ReadFile(files, "payload/clusterhud/"+name)
		if err != nil || len(content) == 0 {
			return p, errors.New("This installer was built without the clusterhud service. Use a build made with stage-payload.py --clusterhud, or install without the head-up display option.")
		}
		data[name] = content
	}
	p.service, p.client = data["libclusterhud-svc.so"], data["libclusterhud.so"]
	p.version = strings.TrimSpace(string(data["clusterhud.version"]))
	if !clusterHUDVersion.MatchString(p.version) {
		return p, errors.New("the bundled clusterhud version is not major.minor.patch")
	}
	return p, nil
}

// The ShiftDeck plugin folder carries the client library ShiftDeck's worker loads.
func clusterHUDPluginFiles(p clusterHUDPayload) map[string]map[string][]byte {
	return map[string]map[string][]byte{"ShiftDeck": {"libclusterhud.so": p.client}}
}

// The shell functions of clusterhud's install rule (docs/INTEGRATION.md there, "Shipping the service with your
// app"), for the unit's ksh.
const clusterHUDShell = `chs_num() { case "$1" in 0) return 0 ;; ''|*[!0-9]*|0*|??????????*) return 1 ;; esac; }
chs_split() {
  case "$1" in *.*.*) ;; *) return 1 ;; esac
  V1=${1%%.*}; r=${1#*.}; V2=${r%%.*}; V3=${r#*.}
  case "$V3" in *.*) return 1 ;; esac
  chs_num "$V1" && chs_num "$V2" && chs_num "$V3"
}
chs_older() {
  chs_split "$2" || return 1
  S1=$V1; S2=$V2; S3=$V3
  chs_split "$1" || return 0
  if [ "$V1" -ne "$S1" ]; then [ "$V1" -lt "$S1" ]; return; fi
  if [ "$V2" -ne "$S2" ]; then [ "$V2" -lt "$S2" ]; return; fi
  [ "$V3" -lt "$S3" ]
}
chs_stop() {
  f=${CHS_SHM_DIR:-/dev/shmem}/clusterhud-pid
  [ -f "$f" ] || return 0
  read -r pid < "$f" || return 0
  chs_num "$pid" && [ "$pid" -gt 0 ] || return 0
  kill -0 "$pid" 2>/dev/null || return 0
  if [ -r "/proc/$pid/exefile" ]; then
    exe=$(cat "/proc/$pid/exefile" 2>/dev/null)
    [ "$exe" = /bin/cat ] || return 0
  fi
  kill -TERM "$pid" 2>/dev/null
  n=0; while [ $n -lt 5 ] && kill -0 "$pid" 2>/dev/null; do sleep 1; n=$((n + 1)); done
  ! kill -0 "$pid" 2>/dev/null
}
`

// Installs or keeps the service. users/shiftdeck records the version this installer put in ("" when it kept
// what was there), so that uninstalling takes away only what it brought.
func clusterHUDInstallScript(stage, version string) []byte {
	var s bytes.Buffer
	fmt.Fprintf(&s, "H=%s\nAPP=%s\nPKG=%s\nnew=%s\n", clusterHUDHome, clusterHUDApp, stage, version)
	s.WriteString(clusterHUDShell)
	s.WriteString(`test ! -L "$H" || { echo 'The clusterhud folder is a symbolic link.' >&2; exit 1; }
mkdir -p "$H/prefs" "$H/users" || exit 1
have=; [ -f "$H/version" ] && read -r have < "$H/version"
mine=
if [ -f "$H/users/$APP" ]; then read -r mine < "$H/users/$APP"; fi
if [ ! -f "$H/libclusterhud-svc.so" ] || chs_older "$have" "$new"; then
  cp "$PKG/libclusterhud-svc.so" "$H/libclusterhud-svc.so.new" && mv "$H/libclusterhud-svc.so.new" "$H/libclusterhud-svc.so" &&
    echo "$new" > "$H/version" || { rm -f "$H/libclusterhud-svc.so.new"; exit 1; }
  echo "$new" > "$H/users/$APP" || exit 1
  echo "installed $new"
  chs_stop || echo "running old service kept until the next reboot"
else
  # Kept: a version this installer put in earlier stays recorded as its own.
  if [ "$mine" != "$have" ]; then mine=; fi
  echo "$mine" > "$H/users/$APP" || exit 1
  echo "kept $have"
fi
`)
	return s.Bytes()
}

// Unregisters ShiftDeck. The service goes only when no other app uses it and it is the copy this installer put in.
func clusterHUDUninstallScript() []byte {
	var s bytes.Buffer
	fmt.Fprintf(&s, "H=%s\nAPP=%s\n", clusterHUDHome, clusterHUDApp)
	s.WriteString(clusterHUDShell)
	s.WriteString(`[ -f "$H/users/$APP" ] && [ ! -L "$H" ] || { echo none; exit 0; }
mine=; read -r mine < "$H/users/$APP"
have=; [ -f "$H/version" ] && read -r have < "$H/version"
rm -f "$H/users/$APP" || exit 1
for other in "$H/users"/* "$H/users"/.[!.]*; do
  if [ -e "$other" ]; then echo shared; exit 0; fi
done
if [ -z "$mine" ] || [ "$mine" != "$have" ]; then echo foreign; exit 0; fi
chs_stop || echo "running service ends at the next reboot"
rm -rf "$H" || exit 1
echo removed
`)
	return s.Bytes()
}

func installClusterHUDService(r remoteRunner, tx string, p clusterHUDPayload) (string, error) {
	stage := tx + "/clusterhud"
	if _, err := r.run("umask 022; mkdir "+stage, nil, 512); err != nil {
		return "", err
	}
	defer func() { _, _ = r.run("rm -f "+stage+"/libclusterhud-svc.so; rmdir "+stage, nil, 512) }()
	path := stage + "/libclusterhud-svc.so"
	if _, err := r.run("umask 022; set -C; cat > "+path, p.service, 512); err != nil {
		return "", fmt.Errorf("could not upload the clusterhud service: %w", err)
	}
	read, err := r.run("cat "+path, nil, len(p.service)+1)
	if err != nil || !bytes.Equal(read, p.service) {
		return "", errors.New("upload verification failed for the clusterhud service")
	}
	out, err := r.run("/bin/sh -s", clusterHUDInstallScript(stage, p.version), 1024)
	if err != nil {
		return "", err
	}
	text := strings.TrimSpace(string(out))
	if strings.HasPrefix(text, "kept ") {
		return fmt.Sprintf("Head-up display: kept the installed clusterhud %s (not older than %s).",
			strings.TrimPrefix(strings.SplitN(text, "\n", 2)[0], "kept "), p.version), nil
	}
	if !strings.HasPrefix(text, "installed ") {
		return "", errors.New("unexpected answer from the clusterhud install")
	}
	message := "Head-up display: installed clusterhud " + p.version + "."
	if strings.Contains(text, "next reboot") {
		message += " The previous service runs until the next restart."
	}
	return message, nil
}

func uninstallClusterHUD(r remoteRunner) (string, error) {
	out, err := r.run("/bin/sh -s", clusterHUDUninstallScript(), 1024)
	if err != nil {
		return "", fmt.Errorf("could not unregister ShiftDeck from clusterhud: %w", err)
	}
	lines := strings.Fields(string(out))
	last := "none"
	if len(lines) > 0 {
		last = lines[len(lines)-1]
	}
	switch last {
	case "removed":
		return "Removed the clusterhud service this installer put in.", nil
	case "shared":
		return "Left the clusterhud service in place for the other apps that use it.", nil
	case "foreign":
		return "Left the clusterhud service in place: another installer put it in.", nil
	}
	return "", nil
}
