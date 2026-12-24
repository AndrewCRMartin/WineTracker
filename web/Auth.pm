package Auth;
# Simple login for the Wine Tracker pages: a username/password file on the server and a
# signed cookie that says "this person is logged in".
#
# On any page that should know who is logged in:
#
#     use Auth qw(logged_in require_login);
#     my $user = logged_in();            # the username, or undef if nobody is logged in
#
#     require_login();                   # or: send visitors who are not logged in back to the
#                                        # home page (call this BEFORE printing anything)
#
# Other functions (used by login.cgi and index.cgi):
#     check_password($user, $pass)       true if the username and password match the file
#     login_cookie($user)                the "Set-Cookie: ..." header line that logs a user in
#     logout_cookie()                    the "Set-Cookie: ..." header line that logs them out
#     login_button(%opts)                prints the full-width Login button (see below)
#
# The password file is plain text, one "username:hash" per line (add users on winemanager's Setup tab).
# The hash is SHA-512 crypt ($6$...), so the passwords themselves are never stored.
#
# Both files (.htpasswd and the cookie secret, .htsecret) live in the same folder as this
# module. Their names MUST start with ".ht": Apache refuses to send such files to browsers,
# and the folder is public. Anyone who could download .htsecret could log in as anybody.
# Removing a user from the file logs them out straight away.
#
# Where logins work from, and how long they last, are set in config.pm or .htconfig.pl
# (loginLocalOnly, loginNetworks, loginBlocked, loginDays; winemanager's Setup tab writes
# the networks to .htconfig.pl). From anywhere else nobody counts as logged in, even with
# a valid cookie, and the Login button is not offered. If those settings are missing or
# wrong, nobody can log in (and the reason goes to the web server's error log).
#
# The cookie holds   username|expiry|signature   where the signature is an HMAC-SHA256 of the
# first two parts made with the secret, so it cannot be forged or edited without the secret.
use strict;
use warnings;
use utf8;
use Exporter 'import';
use Digest::SHA qw(hmac_sha256_hex);
use File::Basename qw(dirname);
use Cwd qw(abs_path);
use config;

# Escape anything that came from the database (or the URL) before it goes into HTML.
sub h {
    my $s = shift // '';
    $s =~ s/&/&amp;/g;  $s =~ s/</&lt;/g;  $s =~ s/>/&gt;/g;
    $s =~ s/"/&quot;/g; $s =~ s/'/&#39;/g;
    return $s;
}

our @EXPORT_OK = qw(login_allowed_here logged_in require_login check_password login_cookie logout_cookie login_button);

# ---- settings ---------------------------------------------------------------------------
my $HERE = dirname(abs_path(__FILE__));                             # the folder this module is in
our $PASSWD_FILE   = $ENV{WINE_PASSWD} // "$HERE/.htpasswd";        # username:hash lines
our $SECRET_FILE   = $ENV{WINE_SECRET} // "$HERE/.htsecret";        # random text, made by winemanager
our $COOKIE_NAME   = 'wine_auth';
our $SESSION_DAYS  = ($config::loginDays // '') =~ /^[1-9][0-9]{0,4}\z/ ? $config::loginDays : 1;   # how long a login lasts

my $USER_RE = qr/^[A-Za-z0-9_.@-]{1,32}$/;
# Used to spend the same time on an unknown username as on a wrong password.
my $DUMMY_HASH = '$6$rounds=100000$dummysaltdummysa$' . ('x' x 86);

# ---- helpers ------------------------------------------------------------------------------
sub _same {                         # compare two strings without stopping at the first difference
    my ($a, $b) = @_;
    return 0 unless defined $a && defined $b && length $a == length $b;
    my $diff = 0;
    $diff |= ord(substr $a, $_, 1) ^ ord(substr $b, $_, 1) for 0 .. length($a) - 1;
    return $diff == 0;
}

my $secret;
sub _secret {
    return $secret if defined $secret;
    open my $fh, '<', $SECRET_FILE or die "Auth: cannot read $SECRET_FILE ($!). Add a login on winemanager's Setup tab to create it.\n";
    chomp($secret = <$fh> // '');
    die "Auth: $SECRET_FILE is too short (need at least 32 characters)\n" if length $secret < 32;
    return $secret;
}

# The cookie is only sent to the folder these scripts are in (e.g. /winetracker/),
# not to every page on the server.
sub _path {
    my $dir = ($ENV{SCRIPT_NAME} // '') =~ s{[^/]*\z}{}r;
    return $dir =~ m{^/[A-Za-z0-9_.~/-]*\z} ? $dir : '/';
}

# ---- where logins are allowed from (settings in config.pm) ----------------------------
sub _ip4 {                          # "192.168.0.5" -> number, or undef if it isn't an IPv4 address
    my $ip = shift // '';
    my @n = $ip =~ /^([0-9]{1,3})\.([0-9]{1,3})\.([0-9]{1,3})\.([0-9]{1,3})\z/ or return undef;
    return undef if grep { $_ > 255 } @n;
    return ($n[0] << 24) | ($n[1] << 16) | ($n[2] << 8) | $n[3];
}

sub _network {                      # "192.168.0.0/24" (or a single address) -> [base, mask]; dies if wrong
    my $net = shift // '';
    my ($base, $bits) = $net =~ m{^([0-9.]+)(?:/([0-9]{1,2}))?\z};
    $bits //= 32;
    my $b = _ip4($base);
    die "Auth: '$net' in config.pm is not an address or address/prefix\n" unless defined $b && $bits <= 32;
    my $mask = $bits ? (0xFFFFFFFF << (32 - $bits)) & 0xFFFFFFFF : 0;
    return [$b & $mask, $mask];
}

# True if logins are allowed from the visitor's address. REMOTE_ADDR is set by Apache from
# the connection itself, so the browser cannot fake it (unlike X-Forwarded-For).
sub login_allowed_here {
    my $ok = eval {
        my $local_only = $config::loginLocalOnly // 1;
        die "Auth: loginLocalOnly in config.pm must be 0 or 1\n" unless $local_only =~ /^[01]\z/;
        my @blocked = map { _network($_) } @config::loginBlocked;     # checks every entry
        my @local   = map { _network($_) } @config::loginNetworks;
        die "Auth: loginNetworks in config.pm is empty, so nobody can log in\n" if $local_only && !@local;

        my $addr = ($ENV{REMOTE_ADDR} // '') =~ s/^::ffff://ir;   # IPv4 address written as IPv6
        my $ip   = _ip4($addr);
        my $in   = sub { my $n = shift; defined $ip && ($ip & $n->[1]) == $n->[0] };
        return 0 if grep { $in->($_) } @blocked;
        return 1 if !$local_only;
        return (grep { $in->($_) } @local) ? 1 : 0;
    };
    if (!defined $ok) { warn $@; return 0 }                  # a mistake in config.pm: nobody logs in
    return $ok;
}

sub _https { return (($ENV{HTTPS} // '') =~ /^(on|1)$/i || ($ENV{REQUEST_SCHEME} // '') eq 'https') ? 1 : 0 }

# ---- the password file ------------------------------------------------------------------
sub _stored_hash {                  # the user's hash from the password file, or undef
    my $user = shift;
    open my $fh, '<:encoding(UTF-8)', $PASSWD_FILE or do { warn "Auth: cannot read $PASSWD_FILE: $!\n"; return undef };
    while (my $line = <$fh>) {
        chomp $line;
        next if $line =~ /^\s*(#|$)/;
        my ($u, $hash) = split /:/, $line, 2;
        return $hash if defined $u && $u eq $user && defined $hash;
    }
    return undef;
}

sub check_password {
    my ($user, $pass) = @_;
    return 0 unless login_allowed_here();
    return 0 unless defined $user && defined $pass && $user =~ $USER_RE && length $pass && length $pass < 1000;

    my $stored = _stored_hash($user);
    my $hash = $stored // $DUMMY_HASH;                  # unknown user: still do the slow check
    my $try  = crypt($pass, $hash);
    die "Auth: this system's crypt() does not support SHA-512 hashes\n"
        if !defined $try || $try !~ /^\$6\$/;
    return (defined $stored && _same($try, $hash)) ? 1 : 0;
}

# ---- the cookie ----------------------------------------------------------------------------
sub login_cookie {
    my $user = shift;
    die "Auth: bad username\n" unless $user =~ $USER_RE;
    my $expires = time + $SESSION_DAYS * 86400;
    my $payload = "$user|$expires";
    my $value   = "$payload|" . hmac_sha256_hex($payload, _secret());
    return "Set-Cookie: $COOKIE_NAME=$value; Path=" . _path() . "; Max-Age=" . ($SESSION_DAYS * 86400)
         . '; HttpOnly; SameSite=Lax' . (_https() ? '; Secure' : '');
}

sub logout_cookie {
    return "Set-Cookie: $COOKIE_NAME=; Path=" . _path() . "; Max-Age=0; HttpOnly; SameSite=Lax" . (_https() ? '; Secure' : '');
}

# The function for other pages: the logged-in username, or undef.
sub logged_in {
    return undef unless login_allowed_here();
    my ($raw) = ($ENV{HTTP_COOKIE} // '') =~ /(?:^|;\s*)\Q$COOKIE_NAME\E=([^;]*)/ or return undef;
    my ($user, $expires, $sig) = $raw =~ /^([A-Za-z0-9_.@-]{1,32})\|(\d{1,12})\|([0-9a-f]{64})$/ or return undef;
    return undef if $expires <= time;
    my $good = eval { hmac_sha256_hex("$user|$expires", _secret()) };
    if (!defined $good) { warn $@; return undef }       # no secret file: nobody counts as logged in
    return undef unless _same($sig, $good);
    return defined _stored_hash($user) ? $user : undef;   # still in the password file?
}

# For pages that are for logged-in people only. Call before printing anything.
sub require_login {
    my $user = logged_in();
    return $user if defined $user;
    print "Status: 303 See Other\r\nLocation: index.cgi?login=required\r\n\r\n";
    exit;
}

# ---- the Login button --------------------------------------------------------------------
#   login_button(user => $user, status => 'failed' | 'required' | '', return => $url)
# Prints a full-width button. Clicking it opens a username/password form that posts to
# login.cgi. When someone is logged in it shows their name and a Log out button instead.
# Needs login.css.
sub login_button {
    my %o      = @_;
    my $user   = $o{user};
    my $status = $o{status} // '';
    my $back   = h($o{return} // 'index.cgi');

    if (!login_allowed_here()) {                       # away from home: no login at all
        print <<"HTML";
<div class="login login-in">
  <div class="login-who"><span class="login-t">Log in</span><span class="login-s">Only available on the home network</span></div>
</div>
HTML
        return;
    }

    if (defined $user) {
        print <<"HTML";
<div class="login login-in">
  <div class="login-who"><span class="login-t">Signed in as @{[ h($user) ]}</span><span class="login-s">Your login lasts $SESSION_DAYS days</span></div>
  <form method="post" action="login.cgi">
    <input type="hidden" name="action" value="logout">
    <input type="hidden" name="return" value="$back">
    <button class="login-out" type="submit">Log out</button>
  </form>
</div>
HTML
        return;
    }

    my $open = $status ne '' ? ' open' : '';
    my $msg  = $status eq 'failed'   ? 'That username and password did not match. Please try again.'
             : $status eq 'required' ? 'Please log in to see that page.'
             :                         '';
    print qq{<details class="login"$open>\n},
          qq{  <summary class="login-btn"><span class="login-text"><span class="login-t">Log in</span>},
          qq{<span class="login-s">Sign in with your username and password</span></span>},
          qq{<span class="login-chev" aria-hidden="true"></span></summary>\n},
          qq{  <form class="login-form" method="post" action="login.cgi">\n};
    print qq{    <p class="login-msg" role="alert">}, h($msg), "</p>\n" if $msg;
    print <<"HTML";
    <input type="hidden" name="return" value="$back">
    <label for="login-user">Username</label>
    <input id="login-user" name="username" type="text" autocomplete="username" autocapitalize="none" spellcheck="false" maxlength="32" required@{[ $msg ? ' autofocus' : '' ]}>
    <label for="login-pass">Password</label>
    <input id="login-pass" name="password" type="password" autocomplete="current-password" maxlength="200" required>
    <button class="apply" type="submit">Log in</button>
  </form>
</details>
HTML
}

1;
