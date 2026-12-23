# Installing Wine Tracker

Wine Tracker keeps a record of a wine cellar: the wines bought, where they are kept (at
home, in bond with a merchant, or in duty-paid storage), and the bottles drunk. It has
three parts:

| Part | What it is | Where it lives |
|---|---|---|
| **Database** | PostgreSQL database `winetracker` holding every wine | On this computer, or on another one |
| **Web site** | Perl CGI pages run by Apache: browse, search, statistics, in-bond costs, and a *Remove a bottle* button for people who log in | The folder you choose, e.g. `/var/www/html/winetracker` |
| **winemanager** | A desktop program (GTK 3) for adding, changing, importing and moving wines | `~/bin/winemanager` |

There are two ways to install it:

* **The script:** run `./install.sh` (section 2). It does everything in section 3 for
  you, on Fedora, Red Hat Enterprise Linux and its rebuilds (Rocky, AlmaLinux, CentOS),
  Debian, Ubuntu, and distributions based on them.
* **By hand:** follow section 3, for other systems or to see what each step does.

Contents:

1. [Before you start](#1-before-you-start)
2. [Installing with install.sh](#2-installing-with-installsh)
3. [Installing by hand](#3-installing-by-hand)
4. [Settings](#4-settings)
5. [Logins](#5-logins)
6. [Adding wines](#6-adding-wines)
7. [Updating](#7-updating)
8. [Troubleshooting](#8-troubleshooting)
9. [Uninstalling](#9-uninstalling)

---

## 1. Before you start

You need:

* A Linux computer, with a user account that can use `sudo`.
* An internet connection, to download the packages.
* The Wine Tracker source: this folder, e.g. from `git clone`.
* To run winemanager, a desktop (it is a graphical program). The web site needs no
  desktop, so a server without one can run the web site and database on their own.

Install as **yourself, not as root**. Your own user becomes the owner of the database,
which is what lets winemanager change it. The script uses `sudo` for the steps that need
it.

---

## 2. Installing with install.sh

From the top folder of the source:

```sh
./install.sh
```

To see what it would do without changing anything, first run:

```sh
./install.sh --dry-run
```

### The questions

It asks a few questions first. Press Enter to take the answer in brackets.

| Question | Default | Meaning |
|---|---|---|
| Folder to install the web pages in | `/var/www/html/winetracker` | Where the pages are copied. The web server must be able to read it, so every folder above it must be open to others (`chmod o+x`). |
| Address of the pages on the web server | `/winetracker` | The site will be `http://yourcomputer/winetracker/`. |
| Keep the database on this computer? | yes | **Yes:** PostgreSQL is installed and set up here. **No:** you give the name of the computer that has the PostgreSQL server (see [3.3](#33-a-database-on-another-computer)). |
| Networks that logins work from | the networks this computer is on, e.g. `192.168.1.0/24` | Logging in (needed to remove bottles) only works from these. |
| Username for logging in to the web site | your username | The first login. It then asks for a password (8 characters or more). Leave it blank to add logins later. |

If a firewall is running (firewalld or ufw), it also asks whether to open the web port to
other computers.

### What it does

1. Finds the distribution and installs the packages listed in [3.1](#31-packages), with
   `dnf`, `yum` or `apt-get`. On Red Hat Enterprise Linux and its rebuilds, it first
   enables EPEL (and CRB), which has the Template Toolkit.
2. **Database:**
   * Sets up PostgreSQL (unless it is on another computer) and starts it.
   * Creates the PostgreSQL roles for you and for the web server (`apache`, or
     `www-data` on Debian and Ubuntu).
   * Creates the database and its tables, with no wines in them yet.
3. **Web site:**
   * Builds the web pages and copies them to the folder.
   * Writes the settings for this computer (`.htconfig.pl`, [section 4](#4-settings)).
   * Configures Apache to run the pages, and sets SELinux labels if SELinux is on.
   * Creates the first login.
   * Starts Apache.
4. Builds winemanager, connected to the database, and installs it in `~/bin`.
5. Fetches the main pages to check that the site works.

At the end it prints the site's address and where the settings are.

### Running it again

`install.sh` can be run again at any time, for example after updating the source
([section 7](#7-updating)). Each run:

* rebuilds and reinstalls the web pages and winemanager;
* keeps the database and its wines, and the logins.

---

## 3. Installing by hand

Commands are shown for Fedora / Red Hat (`dnf`) and Debian / Ubuntu (`apt`). On older
Red Hat systems use `yum` in place of `dnf`.

### 3.1 Packages

| Needed for | Fedora / Red Hat | Debian / Ubuntu |
|---|---|---|
| Web server | `httpd` | `apache2` |
| Database server (if it is on this computer) | `postgresql-server` | `postgresql` |
| Database client | `postgresql` | `postgresql-client` |
| Perl and the modules the pages use | `perl perl-CGI perl-DBI perl-DBD-Pg perl-Text-CSV` | `perl libcgi-pm-perl libdbi-perl libdbd-pg-perl libtext-csv-perl` |
| Building the pages (`tpage`) | `perl-Template-Toolkit` (in EPEL on Red Hat) | `libtemplate-perl` |
| Building winemanager | `gcc make pkgconfig gtk3-devel libpq-devel` (`postgresql-devel` with `yum`) | `gcc make pkg-config libgtk-3-dev libpq-dev` |
| Checking the site | `curl` | `curl` |
| SELinux labels (if SELinux is on) | `policycoreutils-python-utils` | — |

Fedora:

```sh
sudo dnf install httpd postgresql postgresql-server perl perl-CGI perl-DBI perl-DBD-Pg \
    perl-Text-CSV perl-Template-Toolkit gcc make pkgconfig gtk3-devel libpq-devel curl
```

Red Hat Enterprise Linux, Rocky, AlmaLinux: enable EPEL and CRB first, then use the same
command:

```sh
sudo dnf install epel-release
sudo dnf config-manager --set-enabled crb
```

Debian, Ubuntu:

```sh
sudo apt-get update
sudo apt-get install apache2 postgresql postgresql-client perl libcgi-pm-perl libdbi-perl \
    libdbd-pg-perl libtext-csv-perl libtemplate-perl gcc make pkg-config libgtk-3-dev \
    libpq-dev curl
```

### 3.2 The database

Skip this section if the database is on another computer: see [3.3](#33-a-database-on-another-computer).

**Start PostgreSQL.** On Fedora / Red Hat it must be set up first; Debian sets it up
when it is installed.

```sh
sudo postgresql-setup --initdb          # Fedora / Red Hat only (older: postgresql-setup initdb)
sudo systemctl enable --now postgresql
```

**Create the roles and the database.** On this computer each user connects to
PostgreSQL as the role with their own name ("peer" authentication), so no passwords are
needed. Two roles are needed:

* you, who own the database;
* the web server's user: `apache` on Fedora / Red Hat, `www-data` on Debian / Ubuntu.

```sh
sudo -u postgres psql -c "CREATE ROLE \"$USER\" LOGIN"
sudo -u postgres psql -c 'CREATE ROLE "apache" LOGIN'           # or "www-data"
sudo -u postgres psql -c "CREATE DATABASE winetracker OWNER \"$USER\""
```

**Create the tables.** As yourself, from the source folder:

```sh
psql -d winetracker -f db/create.sql
```

`db/create.sql`:

* creates the tables;
* fills in the fixed values: status *At home*, *In bond* and *Tax paid*; sizes *Bottle*,
  *Half* and *Magnum* with their litres; and the duty rate, strength and VAT
  ([section 4](#4-settings));
* lets everyone read the tables;
* lets the role `apache` record bottles drunk (the *Remove a bottle* button).

On Debian / Ubuntu, give that right to `www-data` too:

```sh
psql -d winetracker -c 'GRANT INSERT, UPDATE ON drunk TO "www-data"'
```

(`install.sh` writes `www-data` into `create.sql` as it runs it, instead.)

### 3.3 A database on another computer

The database can be on another computer running PostgreSQL. That server must:

* **Have the database and its tables.** On that server, follow [3.2](#32-the-database).
  Or ask its administrator to create the database for you; then `install.sh` creates the
  tables.
* **Have two roles:**
  * one named after you, owning the database;
  * one named after the web server's user (`apache` or `www-data`), with
    `GRANT INSERT, UPDATE ON drunk` to it.

  `install.sh` creates the web server's role if you are allowed to create roles there;
  otherwise it warns you, and the role must be created there by hand.
* **Accept connections from this computer.** In `postgresql.conf`, set
  `listen_addresses` to include the address it is reached on. Add lines like these to
  `pg_hba.conf`, then reload PostgreSQL:

  ```
  # TYPE  DATABASE     USER      ADDRESS            METHOD
  host    winetracker  apache    192.168.1.10/32    trust
  host    winetracker  yourname  192.168.1.0/24     trust
  ```

  `192.168.1.10` is the web server. Use `www-data` for the web server's user on Debian /
  Ubuntu. Neither the web pages nor winemanager sends a password. So use `trust`, or
  `ident` if the web server runs an ident service, and only for addresses you trust.

Then tell the web pages and winemanager where the database is:

* **The web pages:** set `$config::dbhost` in `.htconfig.pl`
  ([section 4](#4-settings)).
* **winemanager:** build it with `DBCONN` ([3.5](#35-winemanager)).

On Fedora / Red Hat with SELinux on, also let Apache make network connections to
databases:

```sh
sudo setsebool -P httpd_can_network_connect_db on
```

### 3.4 The web site

**Build the pages and copy them** to their folder. The pages are made from the `.tt`
templates by `tpage`. `DEST` is the folder; it is `/home/httpd/html/winetracker` if left
out.

```sh
make -C web
sudo mkdir -p /var/www/html/winetracker
sudo make -C web install DEST=/var/www/html/winetracker
```

**Write the settings for this computer.** Create
`/var/www/html/winetracker/.htconfig.pl`. These are the ones that differ from computer to
computer; [section 4](#4-settings) lists the rest.

```perl
$config::dbname = 'winetracker';
$config::dbhost = '';                         # '' = this computer; or e.g. 'dbserver'
$config::loginLocalOnly = 1;
@config::loginNetworks  = ('192.168.1.0/24'); # networks logins work from
@config::loginBlocked   = ();                 # e.g. a proxy's address (section 5)
1;
```

**Configure Apache.** Create `/etc/httpd/conf.d/winetracker.conf` (Fedora / Red Hat) or
`/etc/apache2/conf-available/winetracker.conf` (Debian / Ubuntu):

```apache
Alias /winetracker "/var/www/html/winetracker"
<Directory "/var/www/html/winetracker">
    Options +ExecCGI -Indexes
    AddHandler cgi-script .cgi
    DirectoryIndex index.cgi
    AllowOverride All
    Require all granted
    <Files ".ht*">
        Require all denied
    </Files>
</Directory>
```

The `.ht*` rule matters. It stops Apache sending the logins (`.htpasswd`), the secret
that signs login cookies (`.htsecret`) and `.htconfig.pl`. The folder's own `.htaccess`
repeats it.

On Debian / Ubuntu, turn on CGI and the configuration:

```sh
sudo a2enmod cgid
sudo a2enconf winetracker
```

**SELinux** (Fedora / Red Hat, if `getenforce` says *Enforcing*): label the folder so
Apache may run the pages, and let it reach the database.

```sh
sudo semanage fcontext -a -t httpd_sys_script_exec_t "/var/www/html/winetracker(/.*)?"
sudo restorecon -R /var/www/html/winetracker
sudo setsebool -P httpd_can_network_connect_db on
```

For a folder under `/home`, also run:

```sh
sudo setsebool -P httpd_enable_homedirs on
```

**Create a login and start Apache.** See [section 5](#5-logins) for logins.

```sh
sudo perl auth/adduser.pl /var/www/html/winetracker/.htpasswd yourname
sudo chown apache:apache /var/www/html/winetracker/.htpasswd /var/www/html/winetracker/.htsecret
sudo systemctl enable --now httpd          # apache2 on Debian / Ubuntu
```

Use `www-data:www-data` in the `chown` command on Debian / Ubuntu.

**Open the firewall**, if other computers should reach the site:

```sh
sudo firewall-cmd --permanent --add-service=http && sudo firewall-cmd --reload   # firewalld
sudo ufw allow 80/tcp                                                            # ufw
```

The site is now at `http://yourcomputer/winetracker/`.

### 3.5 winemanager

**Build it and install it** in `~/bin`:

```sh
make -C gui DBCONN="dbname=winetracker"
make -C gui install DBCONN="dbname=winetracker"
```

`DBCONN` is the database winemanager connects to when no other is given: a PostgreSQL
connection string.

* `dbname=winetracker` is the database on this computer.
* `dbname=winetracker host=dbserver` is one on another computer.
* Without `DBCONN` it is `dbname=winetracker host=db`.

Changing `DBCONN` rebuilds the program. A different database can also be given when it
starts, with `winemanager -d "dbname=..."` or in the environment variable
`WINETRACKER_DB`.

`make install` also copies `gui/winemanager.conf` to `~/.config/winemanager.conf`, unless
there is one there already.

Most systems add `~/bin` to your `PATH` when you next log in, if it exists. Until then,
run it as `~/bin/winemanager`.

---

## 4. Settings

### The web site: config.pm and .htconfig.pl

`web/config.pm` holds the web site's settings. It is copied with the pages, and **every
`make install` replaces it**. So the settings for one computer go in `.htconfig.pl`, in
the same folder as the installed pages, which `make install` never touches. Anything set
in `.htconfig.pl` overrides `config.pm`. `install.sh` writes it from your answers.

| Setting | Default | Meaning |
|---|---|---|
| `$config::dbname` | `winetracker` | The database |
| `$config::dbhost` | `db` | The computer it is on; `''` for this one, through PostgreSQL's local socket |
| `$config::homeStatus` | `At home` | The status of wine at home; only it can be drunk (removed) |
| `$config::bondStatus` | `In bond` | The status of wine in bond (the In-bond page) |
| `$config::loginDays` | `365` | How many days a login lasts |
| `$config::loginLocalOnly` | `1` | `1`: logins only work from `loginNetworks`. `0`: from anywhere |
| `@config::loginNetworks` | `('192.168.0.0/24')` | Networks logins work from, as address/prefix length |
| `@config::loginBlocked` | see `config.pm` | Addresses that can never log in ([section 5](#5-logins)) |

`.htconfig.pl` is Perl: each line sets one setting, and it must end with `1;`. A mistake
in it stops every page, with the reason in the web server's error log.

### winemanager: ~/.config/winemanager.conf

| Section | Holds |
|---|---|
| `[status]` | The names of the statuses for wine at home, in bond and in duty-paid storage |
| `[Add wine]` | Values filled in on the Add wine form when it starts, set on the Config tab |

Any setting missing from the file takes the value built into the program, which is
`gui/winemanager.conf`. A different file can be given with `winemanager -c FILE`.

### Duty, strength, VAT and bottle sizes: in the database

What bringing wine out of bond costs is kept in the database, so winemanager (the
Withdraw Wine tab) and the web site (the In-bond page) always use the same values.
Change them on winemanager's **Config** tab and press **Save**: both use the new values
straight away.

| Setting | Kept in | Starts as | Meaning |
|---|---|---|---|
| Duty rate | `settings` table, `duty_rate` | `30.62` | UK duty on wine (8.5% to 22% alcohol), in pounds per litre of pure alcohol. It changes each 1 February: see <https://www.gov.uk/guidance/alcohol-duty-rates> |
| Average strength | `settings` table, `abv` | `14` | The strength assumed for every wine, in percent alcohol |
| VAT | `settings` table, `vat` | `20` | VAT in percent, charged on the price plus the duty |
| Bottle sizes | `sizes` table, `litres` column | Bottle 0.75, Half 0.375, Magnum 1.5 | Litres in each bottle size |

They can also be changed with SQL, e.g.
`psql -d winetracker -c "UPDATE settings SET value = '31.20' WHERE name = 'duty_rate'"`.
Older versions kept them in `config.pm` and in `[duty]` and `[sizes]` in
`winemanager.conf`; those are no longer read (and winemanager drops them from the file
when it next saves).

---

## 5. Logins

Anyone who can reach the web site can browse it. Logging in is only needed for the
*Remove a bottle* button, which records a bottle as drunk.

Logins are kept in `.htpasswd` in the pages' folder. Each line holds a username and a
salted SHA-512 hash of the password; the passwords themselves are never stored. Manage
them with `auth/adduser.pl`, as root:

```sh
sudo perl auth/adduser.pl /var/www/html/winetracker/.htpasswd alice            # add, or change the password
sudo perl auth/adduser.pl /var/www/html/winetracker/.htpasswd alice --delete   # remove
```

**The first time:**

* `adduser.pl` also creates `.htsecret`, the random secret that signs login cookies.
* Make both files readable only by the web server:

  ```sh
  sudo chown apache:apache /var/www/html/winetracker/.htpasswd /var/www/html/winetracker/.htsecret
  sudo chmod 600 /var/www/html/winetracker/.htpasswd /var/www/html/winetracker/.htsecret
  ```

  Use `www-data` on Debian / Ubuntu. Later changes keep the owner.

Removing a user logs them out straight away. To log everyone out, delete `.htsecret`
and run `adduser.pl` once to make a new one.

**Where logins work from.** Logins only work from the networks in `loginNetworks`, so
someone on the internet cannot log in even with the password. Visits that come through
a *proxy* on your network (for example, one that makes the site reachable from the
internet) all seem to come from the proxy's address. So put that address in
`loginBlocked`; otherwise everyone on the internet would count as local. For the same
reason, `127.0.0.1` (this computer) is not allowed unless you add it to `loginNetworks`.

---

## 6. Adding wines

A new installation has no wines. Add them with winemanager:

* **Add wine** tab: one wine at a time. The pull-downs suggest names already in the
  database.
* **Import** tab: a whole spreadsheet, saved as a CSV file.
  * **The file:** its first row names the columns, in any order and any case. The tab
    lists the names it accepts: *Wine name*, *Type*, *Region*, *Bottles* (or *Cases*),
    *Vintage*, *Price* (or *Case price*), *Location*, *Vendor* (or *Merchant*), *Size*,
    *Drink*, *Score*, *Notes* and others.
  * **Where the wines are:** buttons at the top say whether they are in bond, in
    duty-paid storage or at home.
  * **Checking first:** every row is checked before anything is added, and problems are
    listed by line number.
* **Edit** tab: change any wine.
* **Withdraw Wine** tab: move wine home from bond or storage, adding duty and VAT.
* **Config** tab: the duty rate, strength, VAT and bottle sizes (shared with the web
  site), the status names, and the Add wine defaults.
* **Resolve** tab: take bottles removed on the web site (recorded as drunk) off the
  collection.

`db/populate.pl` is an older loader for a CSV file. It connects to the database on the
computer named `db`; edit `$dbhost` at its top to use it elsewhere.

---

## 7. Updating

Get the new source, then run the installer again:

```sh
git pull
./install.sh
```

Answer the questions as before. The wines and logins are kept.

Or by hand:

```sh
git pull
make -C web && sudo make -C web install DEST=/var/www/html/winetracker
make -C gui DBCONN="dbname=winetracker" && make -C gui install DBCONN="dbname=winetracker"
```

`make install` replaces the pages and `config.pm`, but never `.htconfig.pl`, `.htpasswd`
or `.htsecret`. Each page links to its styles and scripts with a version stamp (`?v=...`),
so browsers fetch the new ones rather than using copies they have kept.

If an update changes the tables, `install.sh` brings them up to date by running
`db/update.sql`, keeping every wine. By hand (as the database's owner):

```sh
psql -d winetracker -f db/update.sql          # add -h HOST for another computer
```

It can be run more than once: anything already done is left alone. `db/create.sql` is
only for a new, empty database.

---

## 8. Troubleshooting

The web server's error log usually says what is wrong:

* `/var/log/httpd/error_log` on Fedora / Red Hat;
* `/var/log/apache2/error.log` on Debian / Ubuntu.

| Symptom | Likely cause, and what to do |
|---|---|
| The browser shows the pages' Perl code, or offers to download them | CGI is not on: check the Apache configuration ([3.4](#34-the-web-site)). On Debian / Ubuntu, run `sudo a2enmod cgid` and restart Apache. |
| *403 Forbidden* for the whole site | Apache cannot read the folder: every folder above it needs `chmod o+x`. With SELinux, check the labels ([3.4](#34-the-web-site)). |
| *500 Internal Server Error* | See the error log. Often a Perl module is missing (install the packages in [3.1](#31-packages)), or there is a mistake in `.htconfig.pl`. |
| Pages load but have no wines, or no tables | The web server cannot reach the database: the error log shows PostgreSQL's message. Check that the role `apache` / `www-data` exists, `$config::dbhost`, and for another computer its `pg_hba.conf` ([3.3](#33-a-database-on-another-computer)). With SELinux: `setsebool -P httpd_can_network_connect_db on`. |
| *Remove a bottle* is greyed out | You are not logged in; or the wine is not at home; or none is left. |
| The Login button is missing, or logging in does nothing | You are not on a network in `loginNetworks`, or your address is in `loginBlocked` ([section 5](#5-logins)). |
| "Please log in again to remove bottles" | The login has expired, or `.htsecret` has changed: log in again. |
| *permission denied for table drunk* in the error log | The web server's role may not record bottles drunk: `GRANT INSERT, UPDATE ON drunk TO apache` (or `"www-data"`). |
| winemanager: *connection to server ... failed* | It is connecting to the wrong database: build it with the right `DBCONN`, or run it with `-d "dbname=winetracker"`. |
| winemanager: *permission denied* when saving | You do not own the database: it must be created with `OWNER` you ([3.2](#32-the-database)). |
| `make -C web` says *tpage: command not found* | Install the Template Toolkit: `perl-Template-Toolkit` or `libtemplate-perl`. |
| `make -C gui` cannot find `gtk/gtk.h` or `libpq-fe.h` | Install `gtk3-devel` and `libpq-devel` (or `libgtk-3-dev` and `libpq-dev`). |
| `install.sh`: *PostgreSQL did not start* | See `sudo journalctl -u postgresql`. Another PostgreSQL may already be using port 5432. |

**Checking the database by hand:**

```sh
psql -d winetracker -c 'SELECT COUNT(*) FROM collection'                  # as yourself
sudo -u apache psql -d winetracker -c 'SELECT COUNT(*) FROM collection'   # as the web server
```

---

## 9. Uninstalling

```sh
sudo rm -r /var/www/html/winetracker                     # the web pages, settings and logins
sudo rm /etc/httpd/conf.d/winetracker.conf               # or, on Debian / Ubuntu:
#   sudo a2disconf winetracker; sudo rm /etc/apache2/conf-available/winetracker.conf
sudo systemctl reload httpd                              # or apache2
rm ~/bin/winemanager ~/.config/winemanager.conf
```

To delete the wines too, which **cannot be undone**:

```sh
sudo -u postgres psql -c 'DROP DATABASE winetracker'
```

The packages installed in [3.1](#31-packages) are left in place, as other programs may
use them.
