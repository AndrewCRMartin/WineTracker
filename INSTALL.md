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

* **The script:** run `./install.sh` (section 2). It installs the packages, PostgreSQL,
  the web pages and winemanager, on Fedora, Red Hat Enterprise Linux and its rebuilds
  (Rocky, AlmaLinux, CentOS), Debian, Ubuntu, and distributions based on them. It only
  asks where the web pages go.
* **By hand:** follow section 3, for other systems or to see what each step does.

Either way, everything else is then set up in winemanager, on its **Setup** tab: the
database (which it can create, with its tables), the networks logins work from, and the
users who can log in.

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

### The question

It asks one question: the **folder to install the web pages in**, by default
`/var/www/html/winetracker`. Press Enter to take that. The web server must be able to
read the folder, so every folder above it must be open to others (`chmod o+x`). The
pages' address is the folder's name: for `/var/www/html/winetracker`, the site is
`http://yourcomputer/winetracker/`.

### What it does

1. Finds the distribution and installs the packages listed in [3.1](#31-packages), with
   `dnf`, `yum` or `apt-get`, including the PostgreSQL server. On Red Hat Enterprise
   Linux and its rebuilds, it first enables EPEL (and CRB), which has the Template
   Toolkit.
2. Sets up PostgreSQL on this computer and starts it. It does not create the database:
   winemanager does that.
3. **Web site:**
   * Builds the web pages and copies them to the folder.
   * Writes the settings for this computer (`.htconfig.pl`, [section 4](#4-settings)),
     unless there are some already. Logins start off working from the networks this
     computer is on; change them on winemanager's Setup tab.
   * Configures Apache to run the pages, and sets SELinux labels if SELinux is on.
   * Starts Apache.
   * If a firewall (firewalld or ufw) would stop other computers reaching the site, it
     says how to let them; it does not change the firewall itself.
4. Builds winemanager, installs it in `~/bin`, and records the web folder in
   `~/.config/winemanager.conf`.
5. Fetches the main page to check that the site answers.

### Then: winemanager's Setup tab

Run `winemanager` (or `~/bin/winemanager`). The first time, there is no database yet, so
it opens with just its **Setup** tab, and a welcome note saying what to do:

1. **Database:** the name (`winetracker`) and host (blank: this computer) are filled in.
   Press **Create database**. It asks for your password (for `sudo`), creates
   the PostgreSQL roles for you and the web server and the database, owned by you, and
   then the tables. Press **Save**, and let winemanager restart: all its tabs appear.
   For a database on another computer, see [3.3](#33-a-database-on-another-computer).
2. **Web site:** check the **Networks** logins work from, and put a proxy, if you have
   one, in **Never from** ([section 5](#5-logins)). **Save** writes them to the web
   site's `.htconfig.pl`.
3. **Users:** add the users who can log in to the web site ([section 5](#5-logins)).

### Running it again

`install.sh` can be run again at any time, for example after updating the source
([section 7](#7-updating)). Each run:

* rebuilds and reinstalls the web pages and winemanager;
* keeps the database and its wines, the settings (`.htconfig.pl` and
  `~/.config/winemanager.conf`), and the logins.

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
| Building winemanager | `gcc make pkgconfig gtk3-devel libpq-devel libxcrypt-devel` (`postgresql-devel` and no `libxcrypt-devel` with `yum`) | `gcc make pkg-config libgtk-3-dev libpq-dev libcrypt-dev` |
| Checking the site | `curl` | `curl` |
| SELinux labels (if SELinux is on) | `policycoreutils-python-utils` | — |

Fedora:

```sh
sudo dnf install httpd postgresql postgresql-server perl perl-CGI perl-DBI perl-DBD-Pg \
    perl-Text-CSV perl-Template-Toolkit gcc make pkgconfig gtk3-devel libpq-devel \
    libxcrypt-devel curl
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
    libpq-dev libcrypt-dev curl
```

### 3.2 The database

Skip this section if the database is on another computer: see [3.3](#33-a-database-on-another-computer).

**Start PostgreSQL.** On Fedora / Red Hat it must be set up first; Debian sets it up
when it is installed.

```sh
sudo postgresql-setup --initdb          # Fedora / Red Hat only (older: postgresql-setup initdb)
sudo systemctl enable --now postgresql
```

**The roles, the database and its tables** are then made by winemanager: the **Create
database** button on its Setup tab ([3.5](#35-winemanager)). What it does, which can
also be done by hand:

* On this computer each user connects to PostgreSQL as the role with their own name
  ("peer" authentication), so no passwords are needed. It creates two roles: you, who
  own the database; and the web server's user, `apache` on Fedora / Red Hat or
  `www-data` on Debian / Ubuntu. Then it creates the database:

  ```sh
  sudo -u postgres psql -c "CREATE ROLE \"$USER\" LOGIN"
  sudo -u postgres psql -c 'CREATE ROLE "apache" LOGIN'           # or "www-data"
  sudo -u postgres psql -c "CREATE DATABASE winetracker OWNER \"$USER\""
  ```

* As you, it runs `db/create.sql` (built into winemanager), with `apache` changed to
  the web server's user:

  ```sh
  psql -d winetracker -f db/create.sql
  psql -d winetracker -c 'GRANT INSERT, UPDATE ON drunk TO "www-data"'   # Debian / Ubuntu
  ```

  `db/create.sql` creates the tables; fills in the fixed values (status *At home*, *In
  bond* and *Tax paid*; sizes *Bottle*, *Half* and *Magnum* with their litres; and the
  duty rate, strength and VAT, [section 4](#4-settings)); lets everyone read the
  tables; and lets the web server record bottles drunk (the *Remove a bottle* button).

* If the database already has its tables, it leaves it alone and says so.

### 3.3 A database on another computer

The database can be on another computer running PostgreSQL. That server must:

* **Have the database, owned by you.** winemanager only creates databases on this
  computer, so on that server create the roles and the database as in
  [3.2](#32-the-database), or ask its administrator to. Then **Create database** on the
  Setup tab creates the tables.
* **Have two roles:**
  * one named after you, owning the database;
  * one named after the web server's user (`apache` or `www-data`). **Create database**
    lets it record bottles drunk if the role is there when it runs.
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

Then put the server's name in **Host** on winemanager's Setup tab, and press **Save**:
that sets it for both winemanager and the web pages ([3.5](#35-winemanager)).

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
computer; [section 4](#4-settings) lists the rest. winemanager's Setup tab changes them
later.

```perl
$config::dbname = 'winetracker';
$config::dbhost = '';                         # '' = this computer; or e.g. 'dbserver'
$config::loginLocalOnly = 1;
@config::loginNetworks = ('192.168.1.0/24');  # logins work from these
@config::loginBlocked = ();                   # and never from these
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

The `.ht*` rule matters. It stops Apache sending `.htconfig.pl`, the settings for this
computer. The folder's own `.htaccess` repeats it.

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

**Start Apache:**

```sh
sudo systemctl enable --now httpd          # apache2 on Debian / Ubuntu
```

Logins are added on winemanager's Setup tab ([section 5](#5-logins)).

**Open the firewall**, if other computers should reach the site:

```sh
sudo firewall-cmd --permanent --add-service=http && sudo firewall-cmd --reload   # firewalld
sudo ufw allow 80/tcp                                                            # ufw
```

The site is now at `http://yourcomputer/winetracker/`.

### 3.5 winemanager

**Build it and install it** in `~/bin`:

```sh
make -C gui
make -C gui install
```

`make install` also copies `gui/winemanager.conf` to `~/.config/winemanager.conf`, unless
there is one there already.

**Set it up.** Set the web folder in `~/.config/winemanager.conf`:

```ini
[web]
folder=/var/www/html/winetracker
```

(or type it in **Folder** on the Setup tab). Then run winemanager. It starts with the
database `winetracker` on this computer. If it cannot use it, it opens with just its
**Setup** tab:

* **Database:** the name, the computer it is on (blank for this one through
  PostgreSQL's local socket), and if needed a PostgreSQL username and password.
  **Test connection** tries them. **Create database** creates the database (on this
  computer) and its tables ([3.2](#32-the-database)).
* **Save** keeps them in `~/.config/winemanager.conf` (readable only by you, as it may
  hold the password), writes the database name and host and the login networks to the
  web site's `.htconfig.pl`, and offers to restart winemanager to use the database.

A database can also be given when it starts, with `winemanager -d "dbname=...
host=..."` or in the environment variable `WINETRACKER_DB`; that is then used instead.

**sudo.** winemanager uses `sudo`, and asks for your password when `sudo` wants it, only
for:

* **Create database**, when the database is on this computer and has to be made (that
  needs PostgreSQL's superuser);
* the logins, `.htpasswd` and `.htsecret`, which must belong to the web server;
* `.htconfig.pl`, but only if you cannot write to the web folder. If you can, winemanager
  writes it itself.

Saving the database settings, and testing the connection, never need it. The password is
asked for once, and kept until winemanager ends. It works on systems where `sudo` needs a
terminal (`requiretty`).

Most systems add `~/bin` to your `PATH` when you next log in, if it exists. Until then,
run it as `~/bin/winemanager`.

---

## 4. Settings

### The web site: config.pm and .htconfig.pl

`web/config.pm` holds the web site's settings. It is copied with the pages, and **every
`make install` replaces it**. So the settings for one computer go in `.htconfig.pl`, in
the same folder as the installed pages, which `make install` never touches. Anything set
in `.htconfig.pl` overrides `config.pm`. `install.sh` writes it the first time, and
winemanager's Setup tab changes the database and the networks in it, keeping any other
lines.

| Setting | Default | Meaning |
|---|---|---|
| `$config::dbname` | `winetracker` | The database (Setup tab) |
| `$config::dbhost` | `db` | The computer it is on; `''` for this one, through PostgreSQL's local socket (Setup tab) |
| `$config::homeStatus` | `At home` | The status of wine at home; only it can be drunk (removed) |
| `$config::bondStatus` | `In bond` | The status of wine in bond (the In-bond page) |
| `$config::loginDays` | `365` | How many days a login lasts |
| `$config::loginLocalOnly` | `1` | `1`: logins only work from `@config::loginNetworks`. `0`: from anywhere (except `@config::loginBlocked`) |
| `@config::loginNetworks` | `('192.168.0.0/24')` | The networks logins work from (Setup tab) |
| `@config::loginBlocked` | `('192.168.0.200')` | Addresses that never may log in, such as a proxy (Setup tab) |

`.htconfig.pl` is Perl: each line sets one setting, and it must end with `1;`. A mistake
in it stops every page, with the reason in the web server's error log.

### winemanager: ~/.config/winemanager.conf

| Section | Holds |
|---|---|
| `[database]` | The database winemanager uses: `name`, `host`, `user` and `password`, set on the Setup tab. Blank `host`: this computer, through PostgreSQL's local socket. |
| `[web]` | `folder`: where the web pages are installed, set by `install.sh` or on the Setup tab |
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

Logins are managed on winemanager's **Setup** tab. The users are kept in `.htpasswd`, in
the pages' folder, which only the web server may read; so winemanager reads and writes it
with `sudo`, which asks for your password:

* **Users:** press **Show users** to list them. Type a username and the password twice,
  and press **Add or change password**: the user can log in straight away. Choose a user
  in the list and press **Remove** to remove them; they are logged out straight away.
  Only a salted SHA-512 hash of each password is stored, never the password itself.
* **The secret that signs login cookies** is made with the first user, in `.htsecret`.
  To log everyone out, delete it (`sudo rm /var/www/html/winetracker/.htsecret`) and
  then add a user or change a password, which makes a new one.

**Where logins work from** is also set on the Setup tab, and saved with **Save**.
Logins only work from the **Networks** listed (such as `192.168.1.0/24`), so someone on
the internet cannot log in even with the password. Visits that come through a *proxy* on
your network (for example, one that makes the site reachable from the internet) all
seem to come from the proxy's address. So put that address in **Never from**; otherwise
everyone on the internet would count as local. For the same reason, `127.0.0.1` (this
computer) is not allowed unless you add it to the networks.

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
* **Setup** tab: the database, the web site's settings, the users who can log in to
  the web site, and the networks logins work from ([section 5](#5-logins)).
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

Give the same folder as before. The wines, settings and logins are kept.

Or by hand:

```sh
git pull
make -C web && sudo make -C web install DEST=/var/www/html/winetracker
make -C gui && make -C gui install
```

`make install` replaces the pages and `config.pm`, but never `.htconfig.pl`. Each page links to its styles and scripts with a version stamp (`?v=...`),
so browsers fetch the new ones rather than using copies they have kept.

If an update changes the tables, winemanager notices when it next starts (the database's
`schema_version`, in the `settings` table, is older than its own), and asks whether to
bring them up to date. It runs `db/update.sql`, keeping every wine; only the database's
owner may. Or by hand (as the owner):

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
| The Login button says logins are only available on the home network, or logging in does nothing | You are not on one of the networks set on winemanager's Setup tab, or your address is in Never from, or no networks have been saved yet ([section 5](#5-logins)). The error log says which. |
| "Please log in again to remove bottles" | The login has expired, or the login secret has changed: log in again. |
| *permission denied for table drunk* in the error log | The web server's role may not record bottles drunk: `GRANT INSERT, UPDATE ON drunk TO apache` (or `"www-data"`). |
| winemanager opens with only its Setup tab | The first time, this is expected: there is no database yet ([section 2](#2-installing-with-installsh)). Later, it cannot connect to the database: the note at the top says why. Put the database right there, or press Create database, then Save. |
| winemanager: *... is not in the sudoers file* | Creating the database and changing the web site's files need `sudo`: your user must be allowed to use it. |
| winemanager: *permission denied* when saving | You do not own the database: it must be created with `OWNER` you ([3.2](#32-the-database)). |
| `make -C web` says *tpage: command not found* | Install the Template Toolkit: `perl-Template-Toolkit` or `libtemplate-perl`. |
| `make -C gui` cannot find `gtk/gtk.h`, `libpq-fe.h` or `crypt.h` | Install `gtk3-devel`, `libpq-devel` and `libxcrypt-devel` (or `libgtk-3-dev`, `libpq-dev` and `libcrypt-dev`). |
| `install.sh`: *PostgreSQL did not start* | See `sudo journalctl -u postgresql`. Another PostgreSQL may already be using port 5432. |
| Create database: *Cannot connect ... does not exist*, on another computer | winemanager only creates databases on this computer: create it there ([3.3](#33-a-database-on-another-computer)). |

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
