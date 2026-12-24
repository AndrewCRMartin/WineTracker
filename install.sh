#!/usr/bin/env bash
# install.sh: installs Wine Tracker on this computer (see INSTALL.md).
#
#   ./install.sh            asks where the web pages go, then installs
#   ./install.sh --dry-run  asks, and shows what it would do
#
# Run it from the top folder of the Wine Tracker source, as an ordinary user
# who can use sudo (not as root). It:
#   1. finds the Linux distribution and installs the packages needed, with
#      dnf, yum or apt-get, including the PostgreSQL server;
#   2. sets up PostgreSQL on this computer and starts it;
#   3. builds the web pages and installs them where you choose, and
#      configures Apache to run them;
#   4. builds winemanager (the program for adding and changing wines) and
#      installs it in ~/bin;
#   5. checks that the web site answers.
# Everything else is set up in winemanager, on its Setup tab: the database
# (it creates it, and its tables, or uses one on another computer), the
# networks logins work from, and the users who can log in.
# It can be run again to update an installation: the database, its wines,
# the settings and the logins are kept.
set -euo pipefail

SRC=$(cd "$(dirname "$0")" && pwd)
DRYRUN=0

# ---- messages and questions -------------------------------------------------

say()  { printf '\n\033[1m==> %s\033[0m\n' "$*"; }
note() { printf '    %s\n' "$*"; }
warn() { printf '\033[1;33mWarning:\033[0m %s\n' "$*" >&2; }
die()  { printf '\033[1;31mError:\033[0m %s\n' "$*" >&2; exit 1; }

# ask VAR "Question" "default": sets VAR to the answer, or the default
ask() {
    local answer
    read -r -p "$2 [$3]: " answer || true
    printf -v "$1" '%s' "${answer:-$3}"
}

# run COMMAND...: runs it, or just shows it with --dry-run
run() {
    if [ "$DRYRUN" = 1 ]; then
        printf '    would run: %s\n' "$*"
    else
        "$@"
    fi
}

# write FILE MODE: writes standard input to FILE as root, or shows it
write() {
    if [ "$DRYRUN" = 1 ]; then
        printf '    would write %s:\n' "$1"
        sed 's/^/        | /'
    else
        sudo tee "$1" >/dev/null
        sudo chmod "$2" "$1"
    fi
}

# ---- the distribution -------------------------------------------------------

# Sets FAMILY (redhat or debian), PKG (dnf, yum or apt-get), and the names of
# the web server's user, service and configuration folder.
detect_distribution() {
    local id='' like='' name='Linux'
    if [ -r /etc/os-release ]; then
        # shellcheck disable=SC1091
        . /etc/os-release
        id=${ID:-}; like=${ID_LIKE:-}; name=${PRETTY_NAME:-$id}
    fi
    case " $id $like " in
        *" debian "*|*" ubuntu "*)
            FAMILY=debian ;;
        *" fedora "*|*" rhel "*|*" centos "*|*" rocky "*|*" almalinux "*)
            FAMILY=redhat ;;
        *)
            if   command -v apt-get >/dev/null; then FAMILY=debian
            elif command -v dnf     >/dev/null; then FAMILY=redhat
            elif command -v yum     >/dev/null; then FAMILY=redhat
            else die "Cannot tell how to install packages on $name: \
it has none of dnf, yum or apt-get. See INSTALL.md to install by hand."
            fi ;;
    esac
    IS_FEDORA=0; [ "$id" = fedora ] && IS_FEDORA=1

    if [ "$FAMILY" = debian ]; then
        PKG=apt-get
        WEBUSER=www-data; WEBSERVICE=apache2
        APACHECONF=/etc/apache2/conf-available/winetracker.conf
    else
        if command -v dnf >/dev/null; then PKG=dnf; else PKG=yum; fi
        WEBUSER=apache; WEBSERVICE=httpd
        APACHECONF=/etc/httpd/conf.d/winetracker.conf
    fi
    say "This is $name: installing packages with $PKG"
}

# ---- step 1: packages -------------------------------------------------------

selinux_on() { command -v selinuxenabled >/dev/null && selinuxenabled; }

install_packages() {
    local pkgs
    if [ "$FAMILY" = debian ]; then
        pkgs=(apache2 postgresql postgresql-client libpq-dev libgtk-3-dev
              libcrypt-dev gcc make
              pkg-config perl libcgi-pm-perl libdbi-perl libdbd-pg-perl
              libtext-csv-perl libtemplate-perl)
        command -v curl >/dev/null || pkgs+=(curl)
        run sudo apt-get update
        run sudo env DEBIAN_FRONTEND=noninteractive apt-get install -y \
            "${pkgs[@]}"
        return
    fi

    # Template Toolkit (and on some versions Text::CSV) comes from EPEL on
    # Red Hat Enterprise Linux and its rebuilds; Fedora has them all.
    if [ "$IS_FEDORA" = 0 ]; then
        say "Enabling the EPEL repository (for perl-Template-Toolkit)"
        run sudo "$PKG" install -y epel-release ||
            warn "Could not install epel-release: see INSTALL.md (EPEL)."
        if [ "$PKG" = dnf ]; then
            run sudo dnf config-manager --set-enabled crb 2>/dev/null ||
            run sudo dnf config-manager --set-enabled powertools \
                2>/dev/null || true
        fi
    fi
    pkgs=(httpd postgresql postgresql-server gtk3-devel gcc make pkgconfig
          perl perl-CGI perl-DBI perl-DBD-Pg perl-Text-CSV
          perl-Template-Toolkit)
    # (some systems have curl-minimal, which the curl package conflicts with)
    command -v curl >/dev/null || pkgs+=(curl)
    # (with yum, crypt() comes with glibc-devel, which gcc brings)
    if [ "$PKG" = dnf ]; then pkgs+=(libpq-devel libxcrypt-devel)
    else                      pkgs+=(postgresql-devel)
    fi
    if selinux_on; then
        if [ "$PKG" = dnf ]; then pkgs+=(policycoreutils-python-utils)
        else                      pkgs+=(policycoreutils-python)
        fi
    fi
    run sudo "$PKG" install -y "${pkgs[@]}"
}

# ---- services ---------------------------------------------------------------

have_systemd() { [ -d /run/systemd/system ]; }

# start_service NAME: starts a service now and at every boot. Without
# systemd (e.g. in a container) it is only started now.
start_service() {
    if have_systemd; then
        run sudo systemctl enable "$1"
        run sudo systemctl restart "$1"
        return
    fi
    # Without systemd nothing has made the folders in /run that services
    # use (for sockets and process ids): make them
    if command -v systemd-tmpfiles >/dev/null; then
        run sudo systemd-tmpfiles --create 2>/dev/null || true
    elif [ "$1" = postgresql ] && [ "$FAMILY" = redhat ]; then
        run sudo install -d -o postgres -g postgres -m 755 /run/postgresql
    fi
    if command -v service >/dev/null && [ -e "/etc/init.d/$1" ]; then
        run sudo service "$1" restart
    elif [ "$1" = httpd ]; then              # (its apachectl needs systemd)
        run sudo httpd -k restart
    elif [ "$1" = apache2 ]; then
        run sudo apachectl -k restart 2>/dev/null ||
        run sudo apachectl -k start
    elif [ "$1" = postgresql ] && command -v pg_lsclusters >/dev/null; then
        local version cluster rest           # Debian: every cluster
        pg_lsclusters -h | while read -r version cluster rest; do
            run sudo pg_ctlcluster "$version" "$cluster" restart ||
            run sudo pg_ctlcluster "$version" "$cluster" start
        done
    elif [ "$1" = postgresql ]; then
        run sudo -u postgres pg_ctl -D /var/lib/pgsql/data \
            -l /var/lib/pgsql/logfile -w restart 2>/dev/null ||
        run sudo -u postgres pg_ctl -D /var/lib/pgsql/data \
            -l /var/lib/pgsql/logfile -w start
    else
        die "Cannot start $1: start it by hand and run install.sh again."
    fi
}

# ---- step 2: PostgreSQL -----------------------------------------------------

# as_postgres SQL: runs SQL as the PostgreSQL superuser, on this computer
as_postgres() {
    (cd / && sudo -u postgres psql -X -qAt -v ON_ERROR_STOP=1 -c "$1")
}

# Sets up PostgreSQL and starts it. The roles, the database and its tables
# are made by winemanager (Setup tab, Create database).
setup_local_postgres() {
    say "Setting up PostgreSQL on this computer"
    if [ "$FAMILY" = redhat ] &&
       ! sudo test -f /var/lib/pgsql/data/PG_VERSION; then
        if have_systemd; then
            run sudo postgresql-setup --initdb ||
            run sudo postgresql-setup initdb
        else
            run sudo -u postgres initdb -D /var/lib/pgsql/data \
                --auth-local=peer --auth-host=scram-sha-256
        fi
    fi
    start_service postgresql
    [ "$DRYRUN" = 1 ] && return
    local i
    for i in $(seq 30); do
        as_postgres 'SELECT 1' >/dev/null 2>&1 && break
        sleep 1
    done
    as_postgres 'SELECT 1' >/dev/null ||
        die "PostgreSQL did not start: see INSTALL.md (Troubleshooting)."
}

# ---- step 3: the web pages --------------------------------------------------

# The local network(s) logins are allowed from, e.g. 192.168.1.0/24: the
# networks this computer is directly on, from /proc/net/route (asked before
# any packages are installed, so not with ip, which may not be there yet)
local_networks() {
    awk 'NR > 1 && $2 != "00000000" && $3 == "00000000" {
             net = ""; bits = 0
             for (i = 7; i >= 1; i -= 2) {        # little-endian hex
                 n = 0
                 for (k = 0; k < 2; k++)
                     n = n * 16 + index("0123456789ABCDEF",
                                        toupper(substr($2, i + k, 1))) - 1
                 net = net (net == "" ? "" : ".") n
                 m = 0
                 for (k = 0; k < 2; k++)
                     m = m * 16 + index("0123456789ABCDEF",
                                        toupper(substr($8, i + k, 1))) - 1
                 for (b = 128; b >= 1; b /= 2) if (m >= b) { bits++; m -= b }
             }
             if (net !~ /^169\.254\./) print net "/" bits
         }' /proc/net/route 2>/dev/null | sort -u | paste -sd' ' -
}

# Settings for this computer, read by config.pm (see INSTALL.md), unless
# there are some already: winemanager's Setup tab changes them
write_local_config() {
    if sudo test -e "$WEBDIR/.htconfig.pl"; then
        note "Kept the settings in $WEBDIR/.htconfig.pl"
        return
    fi
    local nets
    nets=$(local_networks || true)
    nets=$(printf "'%s', " ${nets:-192.168.0.0/24}); nets=${nets%, }
    write "$WEBDIR/.htconfig.pl" 644 <<EOF
# Settings for this computer: they override those in config.pm, which
# 'make install' replaces. 'make install' never touches this file. Its
# name starts with .ht, so the web server never sends it. winemanager's
# Setup tab writes the database and the networks logins work from.

# The database, and the computer it is on ('' for this one)
\$config::dbname = 'winetracker';
\$config::dbhost = '';

# Logins only work from these networks, and never from these addresses
\$config::loginLocalOnly = 1;
@config::loginNetworks = ($nets);
@config::loginBlocked = ();

1;
EOF
}

write_apache_config() {
    write "$APACHECONF" 644 <<EOF
# Wine Tracker (written by install.sh; see INSTALL.md)
Alias $URLPATH "$WEBDIR"
<Directory "$WEBDIR">
    Options +ExecCGI -Indexes
    AddHandler cgi-script .cgi
    DirectoryIndex index.cgi
    AllowOverride All
    Require all granted
    # Never send .ht files, such as .htconfig.pl (settings for this computer)
    <Files ".ht*">
        Require all denied
    </Files>
</Directory>
EOF
    if [ "$FAMILY" = debian ]; then
        run sudo a2enmod -q cgid || run sudo a2enmod -q cgi
        run sudo a2enconf -q winetracker
    fi
}

# SELinux (Fedora, Red Hat): let Apache run the pages and reach the database
setup_selinux() {
    selinux_on || return 0
    say "Setting SELinux labels for $WEBDIR"
    run sudo semanage fcontext -a -t httpd_sys_script_exec_t \
        "$WEBDIR(/.*)?" 2>/dev/null ||
    run sudo semanage fcontext -m -t httpd_sys_script_exec_t "$WEBDIR(/.*)?"
    run sudo restorecon -R "$WEBDIR"
    run sudo setsebool -P httpd_can_network_connect_db on
    case "$WEBDIR" in
        /home/*) run sudo setsebool -P httpd_enable_homedirs on ;;
    esac
}

install_web() {
    say "Building and installing the web pages in $WEBDIR"
    run make -C "$SRC/web" -s
    run sudo mkdir -p "$WEBDIR"
    run sudo make -C "$SRC/web" -s install DEST="$WEBDIR"
    write_local_config
    write_apache_config
    setup_selinux

    if [ "$DRYRUN" = 0 ] && ! sudo -u "$WEBUSER" test -r "$WEBDIR/index.cgi"
    then
        die "The web server ($WEBUSER) cannot read $WEBDIR: every folder \
above it must be open to others (chmod o+x)."
    fi

    say "Starting the web server"
    if [ "$DRYRUN" = 0 ]; then
        sudo apachectl configtest 2>&1 | grep -v '^Syntax OK$' || true
    fi
    start_service "$WEBSERVICE"
}

# The firewall is left alone, but if it would stop other computers
# reaching the web site, this says how to let them
firewall_note() {
    if command -v firewall-cmd >/dev/null &&
       sudo firewall-cmd --state >/dev/null 2>&1 &&
       ! sudo firewall-cmd --list-services | grep -qw http; then
        note "The firewall stops other computers reaching the web site. To"
        note "let them: sudo firewall-cmd --permanent --add-service=http"
        note "          sudo firewall-cmd --reload"
    elif command -v ufw >/dev/null &&
         sudo ufw status 2>/dev/null | grep -q 'Status: active'; then
        note "If ufw stops other computers reaching the web site, let them"
        note "with: sudo ufw allow 80/tcp"
    fi
}

# ---- step 4: winemanager ----------------------------------------------------

# set_setting GROUP KEY VALUE: sets KEY in GROUP of winemanager's settings
# file (adding them if need be), keeping everything else in the file
set_setting() {
    local file="$HOME/.config/winemanager.conf"
    if [ "$DRYRUN" = 1 ]; then
        note "would set $2=$3 in [$1] of $file"
        return
    fi
    S_GROUP=$1 S_KEY=$2 S_VALUE=$3 perl -0777 -i -pe '
        my ($group, $key, $value) = @ENV{qw(S_GROUP S_KEY S_VALUE)};
        my @lines = split /^/m;
        my ($in, $done, $seen) = (0, 0, 0);
        for (@lines) {
            if (/^\s*\[(.*)\]/) {
                $_ = "$key=$value\n$_" if $in && !$done++;
                $in = ($1 eq $group); $seen ||= $in;
            } elsif ($in && /^\s*\Q$key\E\s*=/) {
                $_ = $done++ ? "" : "$key=$value\n";
            }
        }
        push @lines, "$key=$value\n" if $in && !$done;
        push @lines, "\n[$group]\n$key=$value\n" unless $seen;
        $_ = join "", @lines;' "$file"
}

install_winemanager() {
    say "Building winemanager and installing it in ~/bin"
    local file="$HOME/.config/winemanager.conf" fresh=1
    # A settings file with a database already says which (on this
    # computer, or another); otherwise it is on this computer, through
    # PostgreSQL's local socket
    [ -f "$file" ] && grep -q '^[[:space:]]*\[database\]' "$file" && fresh=0
    run make -C "$SRC/gui" -s
    run make -C "$SRC/gui" -s install
    set_setting web folder "$WEBDIR"
    [ "$fresh" = 0 ] || set_setting database host ""
    case ":$PATH:" in
        *":$HOME/bin:"*) ;;
        *) warn "~/bin is not on your PATH: run it as ~/bin/winemanager, or \
log out and in again (most systems add ~/bin when it exists)." ;;
    esac
}

# ---- step 5: check ----------------------------------------------------------

check_site() {
    say "Checking the web site"
    if [ "$DRYRUN" = 1 ]; then
        note "would fetch http://localhost$URLPATH/"
        return
    fi
    # (the other pages need the database, which winemanager makes)
    local code
    code=$(curl -s -o /dev/null -w '%{http_code}' \
           "http://localhost$URLPATH/index.cgi" || echo 000)
    if [ "$code" = 200 ]; then
        note "index.cgi: OK"
    else
        warn "The web site is not working (index.cgi: HTTP $code): see \
INSTALL.md (Troubleshooting); the web server's error log usually says why."
    fi
    return 0
}

# ---- the questions ----------------------------------------------------------

ask_questions() {
    say "One question (press Enter to take the answer in brackets)"
    ask WEBDIR "Folder to install the web pages in" /var/www/html/winetracker
    WEBDIR=${WEBDIR%/}
    [[ $WEBDIR = /* ]] || die "The folder must be a full path, from /."
    [[ $WEBDIR =~ ^[A-Za-z0-9/._-]+$ ]] ||
        die "Use only letters, digits and / . _ - in the folder's name."
    # The pages' address on the web server is the folder's own name
    URLPATH=/$(basename "$WEBDIR")
}

# ---- main -------------------------------------------------------------------

main() {
    case "${1:-}" in
        --dry-run) DRYRUN=1 ;;
        '') ;;
        -h|--help) sed -n '2,/^set -e/p' "$0" | sed '$d; s/^# \{0,1\}//'
                   exit 0 ;;
        *) die "Unknown option $1 (try --help)" ;;
    esac
    [ "$(id -u)" != 0 ] ||
        die "Run install.sh as yourself, not as root: it uses sudo itself."
    [ -f "$SRC/db/create.sql" ] && [ -d "$SRC/web" ] && [ -d "$SRC/gui" ] ||
        die "Run install.sh from the Wine Tracker source folder."
    command -v sudo >/dev/null || die "sudo is needed: see INSTALL.md."
    sudo -v || die "You need to be able to use sudo."
    USER=${USER:-$(id -un)}

    detect_distribution
    ask_questions
    say "Step 1: installing packages"
    install_packages
    say "Step 2: PostgreSQL"
    setup_local_postgres
    say "Step 3: the web site"
    install_web
    firewall_note
    say "Step 4: winemanager"
    install_winemanager
    say "Step 5: checking"
    check_site

    say "Finished"
    note "Web site:    http://$(hostname -f 2>/dev/null ||
                                uname -n)$URLPATH/"
    note "Next:        run winemanager (or ~/bin/winemanager). Its Setup tab"
    note "             creates the database (press Create database, then"
    note "             Save), sets the networks logins work from, and adds"
    note "             the users who can log in."
    note "             Then add wines, or load a spreadsheet (CSV) on its"
    note "             Import tab."
}

main "$@"
