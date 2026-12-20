#!/usr/bin/perl
# Adds a user (or changes their password) in the password file, or removes them.
#
#   perl adduser.pl /var/www/wine/passwd alice           asks for a password
#   perl adduser.pl /var/www/wine/passwd alice --delete  removes the user
#
# The first time, it also creates the "secret" file (next to the password file) that signs
# the login cookies. Afterwards make both files readable by the web server only, e.g.
#   chown apache /var/www/wine/passwd /var/www/wine/secret && chmod 600 /var/www/wine/passwd /var/www/wine/secret
# (the web server's user is "apache" on Fedora/Red Hat, "www-data" on Debian/Ubuntu).
# This is only needed once: later changes keep the password file's owner and permissions.
use strict;
use warnings;
use Errno qw(ENOENT);

umask 077;                                             # new files are private from the start

my ($file, $user, $flag) = @ARGV;
die "usage: perl adduser.pl PASSWORD_FILE USERNAME [--delete]\n" unless defined $file && defined $user;
die "Username must be 1-32 letters, digits, or . _ @ -\n" unless $user =~ /^[A-Za-z0-9_.@-]{1,32}$/;

sub random_chars {
    my ($n, $set) = @_;
    open my $r, '<:raw', '/dev/urandom' or die "cannot read /dev/urandom: $!\n";
    read($r, my $bytes, $n) == $n or die "short read\n";
    return join '', map { substr($set, ord($_) % length($set), 1) } split //, $bytes;
}

sub ask {
    my $prompt = shift;
    if (-t STDIN) {
        print $prompt;
        system 'stty', '-echo';
        my $p = <STDIN>;
        system 'stty', 'echo';
        print "\n";
        return defined $p ? do { chomp $p; $p } : '';
    }
    my $p = <STDIN>;                                   # piped in, e.g. echo secret | perl adduser.pl ...
    return defined $p ? do { chomp $p; $p } : '';
}

my @lines;
my @stat;                                              # of the existing file, if there is one
if (open my $in, '<:encoding(UTF-8)', $file) {
    @stat  = stat $in;
    @lines = <$in>;
    chomp @lines;
    close $in;
} elsif ($! != ENOENT) {                               # it exists but we can't read it: don't replace it
    die "cannot read $file: $!. Nothing was changed.\n";
}
my @others = grep { !/^\Q$user\E:/ } @lines;

if (defined $flag && $flag eq '--delete') {
    write_file(@others);
    print "Removed $user (if they existed).\n";
    exit;
}

my $pw = ask("Password for $user: ");
die "Password must be at least 8 characters.\n" if length $pw < 8;
if (-t STDIN) { die "The two passwords did not match.\n" if $pw ne ask('Again: ') }

my $salt = random_chars(16, join '', ('.', '/', 0 .. 9, 'a' .. 'z', 'A' .. 'Z'));
my $hash = crypt($pw, "\$6\$rounds=100000\$$salt\$");
die "This system's crypt() does not support SHA-512 hashes.\n" if !defined $hash || $hash !~ /^\$6\$/;
write_file(@others, "$user:$hash");
print((@others == @lines - 0 && !grep({ /^\Q$user\E:/ } @lines)) ? "Added $user.\n" : "Updated $user.\n");

# the cookie-signing secret
(my $secret_file = $file) =~ s{[^/]*$}{secret};
unless (-e $secret_file) {
    open my $s, '>', $secret_file or die "cannot write $secret_file: $!\n";
    chmod 0600, $secret_file;
    print $s random_chars(48, join '', (0 .. 9, 'a' .. 'z', 'A' .. 'Z')), "\n";
    close $s or die "write failed: $!\n";
    my ($uid, $gid) = (stat $file)[4, 5];              # same owner as the password file
    chown $uid, $gid, $secret_file or warn "cannot set the owner of $secret_file: $!\n";
    print "Created $secret_file\n";
}

sub write_file {
    my @out = @_;
    my $tmp = "$file.tmp$$";
    open my $o, '>:encoding(UTF-8)', $tmp or die "cannot write $tmp: $!\n";
    print $o "$_\n" for @out;
    close $o or give_up($tmp, "write failed: $!");
    if (@stat) {                                       # keep the owner and permissions of the old file
        my ($mode, $uid, $gid) = @stat[2, 4, 5];
        my ($new_uid, $new_gid) = (stat $tmp)[4, 5];
        if ($new_uid != $uid || $new_gid != $gid) {
            chown $uid, $gid, $tmp or give_up($tmp, "cannot keep the owner of $file: $! (try running this as root)");
        }
        chmod $mode & 0777, $tmp or give_up($tmp, "cannot keep the permissions of $file: $!");
    }
    rename $tmp, $file or give_up($tmp, "cannot replace $file: $!");
}

sub give_up {                                          # remove the temporary file and stop
    my ($tmp, $message) = @_;
    unlink $tmp;
    die "$message. Nothing was changed.\n";
}
