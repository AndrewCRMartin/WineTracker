#!/usr/bin/env bash
# install.sh: installs Wine Tracker on this computer (see INSTALL.md).
#
#   ./install.sh            asks a few questions, then installs everything
#   ./install.sh --dry-run  asks the questions and shows what it would do
#
# Run it from the top folder of the Wine Tracker source, as an ordinary user
# who can use sudo (not as root). It:
#   1. finds the Linux distribution and installs the packages needed, with
#      dnf, yum or apt-get;
#   2. sets up PostgreSQL (or uses a database server elsewhere) and creates
#      the winetracker database and its tables;
#   3. builds the web pages and installs them where you choose, configures
#      Apache to run them, and creates the first login;
#   4. builds winemanager (the program for adding and changing wines) and
#      installs it in ~/bin;
#   5. checks that the web site answers.
# It can be run again to update an installation: the database, its wines and
# the logins are kept.
set -euo pipefail

SRC=$(cd "$(dirname "$0")" && pwd)
DRYRUN=0
DBNAME=winetracker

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

# confirm "Question" y|n: true if the answer is yes
confirm() {
    local answer hint
    if [ "$2" = y ]; then hint='Y/n'; else hint='y/N'; fi
    read -r -p "$1 [$hint]: " answer || true
    answer=${answer:-$2}
    [[ $answer =~ ^[Yy] ]]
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
        pkgs=(apache2 postgresql-client libpq-dev libgtk-3-dev gcc make
              pkg-config perl libcgi-pm-perl libdbi-perl libdbd-pg-perl
              libtext-csv-perl libtemplate-perl)
        [ "$DBLOCAL" = 1 ] && pkgs+=(postgresql)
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
    pkgs=(httpd postgresql gtk3-devel gcc make pkgconfig perl perl-CGI
          perl-DBI perl-DBD-Pg perl-Text-CSV perl-Template-Toolkit)
    # (some systems have curl-minimal, which the curl package conflicts with)
    command -v curl >/dev/null || pkgs+=(curl)
    if [ "$PKG" = dnf ]; then pkgs+=(libpq-devel)
    else                      pkgs+=(postgresql-devel)
    fi
    [ "$DBLOCAL" = 1 ] && pkgs+=(postgresql-server)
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

# ---- step 2: the database ---------------------------------------------------

# psql_db ARGS...: runs psql on the winetracker database as you
psql_db() {
    if [ "$DBLOCAL" = 1 ]; then psql -X -d "$DBNAME" "$@"
    else                        psql -X -h "$DBHOST" -d "$DBNAME" "$@"
    fi
}

# as_postgres SQL: runs SQL as the PostgreSQL superuser, on this computer
as_postgres() {
    (cd / && sudo -u postgres psql -X -qAt -v ON_ERROR_STOP=1 -c "$1")
}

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

# make_role NAME: creates a PostgreSQL role that can log in, if missing.
# On this computer each user logs in to PostgreSQL as the role with their
# own name (peer authentication), so no passwords are needed.
make_role() {
    if [ "$DRYRUN" = 1 ]; then
        note "would create the PostgreSQL role $1 (if missing)"
        return
    fi
    if [ -z "$(as_postgres "SELECT 1 FROM pg_roles WHERE rolname = '$1'")" ]
    then
        as_postgres "CREATE ROLE \"$1\" LOGIN" >/dev/null
        note "Created the PostgreSQL role $1"
    fi
}

setup_database() {
    if [ "$DBLOCAL" = 1 ]; then
        setup_local_postgres
        make_role "$USER"
        make_role "$WEBUSER"
        if [ "$DRYRUN" = 1 ]; then
            note "would create the database $DBNAME (if missing)"
        elif [ -z "$(as_postgres \
                "SELECT 1 FROM pg_database WHERE datname = '$DBNAME'")" ]
        then
            as_postgres "CREATE DATABASE $DBNAME OWNER \"$USER\"" >/dev/null
            note "Created the database $DBNAME, owned by $USER"
        fi
    fi

    say "Creating the tables (if they are not there already)"
    if [ "$DRYRUN" = 1 ]; then
        note "would run db/create.sql, granting $WEBUSER its rights (or" \
             "db/update.sql if the tables are there)"
        return
    fi
    local have
    have=$(psql_db -qAt -c "SELECT 1 FROM information_schema.tables
                            WHERE table_name = 'collection'") ||
        die "Cannot connect to the database $DBNAME$([ "$DBLOCAL" = 1 ] ||
             echo " on $DBHOST") as $USER: see INSTALL.md (database)."
    # On another computer, the web server's role may not be there yet: try
    # to create it (which needs the right to create roles there)
    local webrole=1
    if [ "$DBLOCAL" = 0 ] && [ -z "$(psql_db -qAt -c \
            "SELECT 1 FROM pg_roles WHERE rolname = '$WEBUSER'")" ]; then
        if psql_db -q -c "CREATE ROLE \"$WEBUSER\" LOGIN" 2>/dev/null; then
            note "Created the PostgreSQL role $WEBUSER on $DBHOST"
        else
            webrole=0
            warn "There is no PostgreSQL role $WEBUSER on $DBHOST and you \
cannot create it: see INSTALL.md (database on another computer)."
        fi
    fi
    if [ -z "$have" ]; then
        # db/create.sql gives the web server (the role 'apache') the right
        # to record bottles drunk: use this system's web server user, or
        # leave that out if it has no role.
        if [ "$webrole" = 1 ]; then
            sed "s/ TO apache;/ TO \"$WEBUSER\";/" "$SRC/db/create.sql"
        else
            grep -v ' TO apache;' "$SRC/db/create.sql"
        fi | psql_db -q -v ON_ERROR_STOP=1 >/dev/null
        note "Created the tables, with no wines in them yet"
    else
        note "The tables are already there: the wines in them are kept"
        # Bring tables made by an older create.sql up to date (it leaves
        # alone anything already done)
        psql_db -q -v ON_ERROR_STOP=1 -f "$SRC/db/update.sql" \
                >/dev/null 2>&1 ||
            die "Could not bring the tables up to date with db/update.sql:" \
                "run it by hand to see why (INSTALL.md, Updating)."
        note "Brought the tables up to date (db/update.sql)"
        [ "$webrole" = 1 ] &&
        psql_db -q -c "GRANT INSERT, UPDATE ON drunk TO \"$WEBUSER\"" ||
            warn "Could not let $WEBUSER record bottles drunk: see \
INSTALL.md (database)."
    fi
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

# Settings for this computer, read by config.pm (see INSTALL.md)
write_local_config() {
    local nets='' net
    for net in $LOGINNETS; do nets+="'$net', "; done
    write "$WEBDIR/.htconfig.pl" 644 <<EOF
# Settings for this computer, written by install.sh: they override those in
# config.pm, which 'make install' replaces. 'make install' never touches this
# file. Its name starts with .ht, so the web server never sends it.

# The database, and the computer it is on ('' for this one)
\$config::dbname = '$DBNAME';
\$config::dbhost = '$( [ "$DBLOCAL" = 1 ] || echo "$DBHOST" )';

# Logins only work from these networks (address/prefix length)
\$config::loginLocalOnly = 1;
@config::loginNetworks  = (${nets%, });
# Addresses that can never log in, e.g. a proxy that all visits from the
# internet come through (they would look local)
@config::loginBlocked   = ();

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
    # Never send the login files (.htpasswd, .htsecret) or .htconfig.pl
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

    if sudo test -s "$WEBDIR/.htpasswd"; then
        note "Logins are kept (add more with auth/adduser.pl)"
    elif [ -n "$WEBLOGIN" ]; then
        say "Creating the login $WEBLOGIN (to remove bottles on the web site)"
        run sudo perl "$SRC/auth/adduser.pl" "$WEBDIR/.htpasswd" "$WEBLOGIN"
    fi
    if sudo test -e "$WEBDIR/.htpasswd" || [ "$DRYRUN" = 1 ]; then
        run sudo chown "$WEBUSER:$WEBUSER" "$WEBDIR/.htpasswd" \
            "$WEBDIR/.htsecret"
        run sudo chmod 600 "$WEBDIR/.htpasswd" "$WEBDIR/.htsecret"
    fi

    say "Starting the web server"
    if [ "$DRYRUN" = 0 ]; then
        sudo apachectl configtest 2>&1 | grep -v '^Syntax OK$' || true
    fi
    start_service "$WEBSERVICE"
}

open_firewall() {
    if command -v firewall-cmd >/dev/null &&
       sudo firewall-cmd --state >/dev/null 2>&1; then
        if confirm "Let other computers reach the web site (open http in \
the firewall)?" y; then
            run sudo firewall-cmd --permanent --add-service=http
            run sudo firewall-cmd --reload
        fi
    elif command -v ufw >/dev/null &&
         sudo ufw status 2>/dev/null | grep -q 'Status: active'; then
        if confirm "Let other computers reach the web site (allow port 80 \
in ufw)?" y; then
            run sudo ufw allow 80/tcp
        fi
    fi
}

# ---- step 4: winemanager ----------------------------------------------------

install_winemanager() {
    local conn="dbname=$DBNAME"
    [ "$DBLOCAL" = 1 ] || conn+=" host=$DBHOST"
    say "Building winemanager (database \"$conn\") and installing it in ~/bin"
    run make -C "$SRC/gui" -s DBCONN="$conn"
    run make -C "$SRC/gui" -s install DBCONN="$conn"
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
    local page code ok=1
    for page in index.cgi everything.cgi inbond.cgi stats.cgi; do
        code=$(curl -s -o /dev/null -w '%{http_code}' \
               "http://localhost$URLPATH/$page" || echo 000)
        if [ "$code" = 200 ]; then
            note "$page: OK"
        else
            note "$page: failed (HTTP $code)"; ok=0
        fi
    done
    if ! curl -s "http://localhost$URLPATH/everything.cgi" |
         grep -q '<table'; then
        note "everything.cgi did not show the table of wines"; ok=0
    fi
    [ "$ok" = 1 ] || warn "The web site is not working yet: see INSTALL.md \
(Troubleshooting); the web server's error log usually says why."
    return 0
}

# ---- the questions ----------------------------------------------------------

ask_questions() {
    say "A few questions (press Enter to take the answer in brackets)"
    ask WEBDIR "Folder to install the web pages in" /var/www/html/winetracker
    WEBDIR=${WEBDIR%/}
    [[ $WEBDIR = /* ]] || die "The folder must be a full path, from /."
    ask URLPATH "Address of the pages on the web server" /winetracker
    URLPATH=/${URLPATH#/}; URLPATH=${URLPATH%/}

    if confirm "Keep the database on this computer (installs PostgreSQL)?" y
    then
        DBLOCAL=1; DBHOST=''
    else
        DBLOCAL=0
        ask DBHOST "Name of the computer with the PostgreSQL server" db
    fi

    LOGINNETS=$(local_networks || true)
    ask LOGINNETS "Networks that logins work from (space between them)" \
        "${LOGINNETS:-192.168.0.0/24}"
    for net in $LOGINNETS; do
        [[ $net =~ ^[0-9]{1,3}(\.[0-9]{1,3}){3}/[0-9]{1,2}$ ]] ||
            die "'$net' is not a network like 192.168.1.0/24."
    done

    WEBLOGIN=''
    if ! sudo test -s "$WEBDIR/.htpasswd" 2>/dev/null; then
        ask WEBLOGIN "Username for logging in to the web site (blank: none \
yet)" "$USER"
        [ -z "$WEBLOGIN" ] || [[ $WEBLOGIN =~ ^[A-Za-z0-9_.@-]{1,32}$ ]] ||
            die "Usernames are 1-32 letters, digits, or . _ @ -"
    fi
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
    say "Step 2: the database"
    setup_database
    say "Step 3: the web site"
    install_web
    open_firewall
    say "Step 4: winemanager"
    install_winemanager
    say "Step 5: checking"
    check_site

    say "Finished"
    note "Web site:    http://$(hostname -f 2>/dev/null ||
                                uname -n)$URLPATH/"
    note "winemanager: run winemanager (or ~/bin/winemanager) to add wines,"
    note "             or use its Import tab to load a spreadsheet (CSV)."
    note "Settings:    $WEBDIR/.htconfig.pl and ~/.config/winemanager.conf"
    note "More logins: sudo perl $SRC/auth/adduser.pl $WEBDIR/.htpasswd NAME"
}

main "$@"
