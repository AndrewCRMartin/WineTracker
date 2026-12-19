package Auth;
# Simple login for the Vine & Cellar pages: a username/password file on the server and a
# signed cookie that says "this person is logged in".
#
# On any page that should know who is logged in:
#
#     use Auth qw(logged_in require_login);
#     my $user = logged_in();            # the username, or undef if nobody is logged in
#
#     require_login();                   # or: send visitors who are not logged in back to the
#                                        # shop page (call this BEFORE printing anything)
#
# Other functions (used by login.cgi and index.cgi):
#     check_password($user, $pass)       true if the username and password match the file
#     login_cookie($user)                the "Set-Cookie: ..." header line that logs a user in
#     logout_cookie()                    the "Set-Cookie: ..." header line that logs them out
#     login_button(%opts)                prints the full-width Login button (see below)
#
# The password file is plain text, one "username:hash" per line (add users with adduser.pl).
# The hash is SHA-512 crypt ($6$...), so the passwords themselves are never stored. Keep the
# file, and the cookie "secret" file, OUTSIDE the web server's public folder.
#
# The cookie holds   username|expiry|signature   where the signature is an HMAC-SHA256 of the
# first two parts made with the secret, so it cannot be forged or edited without the secret.
use strict;
use warnings;
use utf8;
use Exporter 'import';
use Digest::SHA qw(hmac_sha256_hex);
use WineShop qw(h);

our @EXPORT_OK = qw(logged_in require_login check_password login_cookie logout_cookie login_button);

# ---- settings ---------------------------------------------------------------------------
our $PASSWD_FILE   = $ENV{WINE_PASSWD} // '/var/www/wine/passwd';   # username:hash lines
our $SECRET_FILE   = $ENV{WINE_SECRET} // '/var/www/wine/secret';   # random text, made by adduser.pl
our $COOKIE_NAME   = 'wine_auth';
our $SESSION_HOURS = 8;                                              # how long a login lasts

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
    open my $fh, '<', $SECRET_FILE or die "Auth: cannot read $SECRET_FILE ($!). Run adduser.pl to create it.\n";
    chomp($secret = <$fh> // '');
    die "Auth: $SECRET_FILE is too short (need at least 32 characters)\n" if length $secret < 32;
    return $secret;
}

sub _https { return (($ENV{HTTPS} // '') =~ /^(on|1)$/i || ($ENV{REQUEST_SCHEME} // '') eq 'https') ? 1 : 0 }

# ---- the password file ------------------------------------------------------------------
sub check_password {
    my ($user, $pass) = @_;
    return 0 unless defined $user && defined $pass && $user =~ $USER_RE && length $pass && length $pass < 1000;

    my $stored;
    if (open my $fh, '<:encoding(UTF-8)', $PASSWD_FILE) {
        while (my $line = <$fh>) {
            chomp $line;
            next if $line =~ /^\s*(#|$)/;
            my ($u, $hash) = split /:/, $line, 2;
            if (defined $u && $u eq $user && defined $hash) { $stored = $hash; last }
        }
    } else {
        warn "Auth: cannot read $PASSWD_FILE: $!\n";
    }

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
    my $expires = time + $SESSION_HOURS * 3600;
    my $payload = "$user|$expires";
    my $value   = "$payload|" . hmac_sha256_hex($payload, _secret());
    return "Set-Cookie: $COOKIE_NAME=$value; Path=/; Max-Age=" . ($SESSION_HOURS * 3600)
         . '; HttpOnly; SameSite=Lax' . (_https() ? '; Secure' : '');
}

sub logout_cookie {
    return "Set-Cookie: $COOKIE_NAME=; Path=/; Max-Age=0; HttpOnly; SameSite=Lax" . (_https() ? '; Secure' : '');
}

# The function for other pages: the logged-in username, or undef.
sub logged_in {
    my ($raw) = ($ENV{HTTP_COOKIE} // '') =~ /(?:^|;\s*)\Q$COOKIE_NAME\E=([^;]*)/ or return undef;
    my ($user, $expires, $sig) = $raw =~ /^([A-Za-z0-9_.@-]{1,32})\|(\d{1,12})\|([0-9a-f]{64})$/ or return undef;
    return undef if $expires <= time;
    my $good = eval { hmac_sha256_hex("$user|$expires", _secret()) };
    if (!defined $good) { warn $@; return undef }       # no secret file: nobody counts as logged in
    return _same($sig, $good) ? $user : undef;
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
# Needs /css/login.css.
sub login_button {
    my %o      = @_;
    my $user   = $o{user};
    my $status = $o{status} // '';
    my $back   = h($o{return} // 'index.cgi');

    if (defined $user) {
        print <<"HTML";
<div class="login login-in">
  <div class="login-who"><span class="login-t">Signed in as @{[ h($user) ]}</span><span class="login-s">Your login lasts $SESSION_HOURS hours</span></div>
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
