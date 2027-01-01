# What KPuppy's server keeps

This is about one thing alone: the sign-in that your devices can share (beta). Without it KPuppy talks to the cinemas and has no server of its own.

- **There's no account.** No name, e-mail or password is asked for. Nothing is on the server until you press "Sign in on another device" in the settings
- **What's kept then:** for each of the two cinemas a record with a random-looking number, a version, the time a device last asked for it, and the cinema's sign-in, encrypted. For KinoPub that's its tokens, for VoKino its token and the e-mail of your account there
- **Who can read it:** only your devices. They made the key, and the server never has it. Whoever runs the server sees numbers and encrypted text
- **While a device joins:** the server passes on what the two devices say to each other. It's good for 5 minutes and is deleted within a day
- **Your IP address** is seen by the server as by every other. It's used to limit the number of requests. KPuppy doesn't store it, and the server's request log is switched off
- **What for:** only to sign your other devices in, as you asked (Article 6(1)(b) GDPR). No statistics, no advertising, and it's passed on to nobody but the host
- **Where:** at Cloudflare, which runs the server and handles the requests [on its customers' behalf](https://www.cloudflare.com/cloudflare-customer-dpa/). The database is restricted to the EU. The requests are answered by Cloudflare's computers near you, and Cloudflare, Inc. is in the USA: it's certified under the EU-U.S. Data Privacy Framework

## How long, and how to delete it

- **At once:** "Delete the shared sign-in" in the settings of any of the devices. That device stays signed in to the cinemas. The others are signed out when they next reach the server
- **By itself:** after 90 days in which none of your devices has asked for it
- What's left of a deleted record for 90 days is its number, so that no other device brings it back. Cloudflare's database can be put back to an earlier minute for 7 days, and after that the deleted text is gone there too
- "Sign out" only takes that device out. The record stays for the others
- If you've lost all the devices, nobody can find your record, we can't either: it goes after the 90 days. To stop the sign-in itself, remove the device in your account at the cinema

## Your rights

You may ask what's kept about you, have it corrected, deleted, restricted or handed over, object, and complain to a data protection authority. As the server doesn't know whose a record is, the app is the way to delete it: it alone knows the number.
