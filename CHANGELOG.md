# Changelog

## Next

- KPuppy runs on an iPad and an iPhone. There's no package for it to download yet: it's built and signed with an Apple account of your own
- On a phone everything is drawn larger, the menu is a bar at the foot, and on an iPhone the picture behind it all goes to the screen's edges, under the camera too. It can be held upright or sideways, and turned while a film plays
- Phones and tablets get a look of their own, first Home, the catalogue's rows, "My list" and the menu: Material on Android, the system's own on an iPhone and an iPad. The menu has four parts: Home, Catalogue, My list with the downloads and the settings, and Search
- A tablet can be held upright too
- VoKino's posters no longer wait for its slow answers, and the catalogue is there as you left it when you come back within ten minutes
- There Home begins with what you watched last, films and series, each with a frame, the episode and how much of it is left
- A film's or a series' page there has one main button that says what it goes on with, four actions under it and the rest behind "⋯"; the episodes are a list by season, on a tablet beside the description
- The catalogue there is one grid of titles with its filters over it: the order, the genre, the year, the country, the rating and 4K. The search has the device's own keyboard, remembers what you looked for lately and offers the genres
- The downloads and the settings are there as the device's own lists
- The player there has the device's own buttons and bar, and one panel for the voice, the subtitles and the quality. While the film is on a TV, a phone or a tablet held upright is its remote. A TV can also be chosen on a title's page
- KinoPub's films and episodes can be downloaded to an iPad, an iPhone and an Android tablet or phone, in the quality and with the voice you choose, and watched without a network. They're in "Downloads", where the app opens when the cinema doesn't answer
- A download can be paused and gone on with: press it in "Downloads"
- On a phone or a tablet the round button of a card in "Continue watching" plays at once; the rest of the card opens the title's page
- On an iPad and an iPhone a film goes on in a small window when the app goes behind another, and a button in the player puts it there while you look for something else in the app
- Series you follow that have new episodes are in a row of their own on the home screen
- In the view for fingers a new bookmark folder is named in a small window with the device's keyboard
- In the view for fingers a film can be sent to a TV by the button in the player's corner: from an iPad or an iPhone by AirPlay, from Android to a Chromecast. The subtitles aren't shown there yet
- You're no longer signed out of KinoPub when its server answers wrongly for a moment or the token is renewed twice at once
- The place in a film is sent once more when the cinema didn't take it, and the settings can't be lost when the TV is switched off while they're written
- Continue goes to the episode you've begun, not to the first unwatched one; an episode left during its credits counts as watched
- Subtitles' long lines are broken instead of running off the screen
- The hints in the view for fingers speak of taps, not of the remote's keys
- Posters come sooner while a list is scrolled fast, and less memory is held by pictures on Android
- Android no longer copies the app's files to a Google backup
- "Play from the start" for a title that was begun: in its menu, on its page, and in the player for the first seconds; begun from the start, the player offers the place it was left at
- In the view for fingers Back on the home screen quits at the second press
- After a film the page's focus is on what's next; Back from how subtitles look returns to their list
- In the player the yellow key opens the qualities, and the buttons for the voices, the subtitles and the qualities have the colour of their key. The blue key shows the log everywhere

## 1.4.1

- The package for LG TVs installs on webOS 5, where the TV turned it down ("ipk verified failed", code -5) because the dates of the files in it were all 0. Thanks to [@werat](https://github.com/werat) for finding and fixing it

## 1.4.0

- KPuppy runs on Android 7 and later: TVs, tablets and phones. Each release has an `.apk` for them next to the TV's `.ipk`
- A view for fingers, chosen by itself on a tablet or a phone; "View" in the settings changes it. Lists follow the finger, a tap opens, and a finger held on a title or an episode opens its menu
- In the player, a finger up or down the left side changes the brightness and on the right side the volume; two taps at a side go 10 s back or forward, and each further tap adds as much
- OK held on an episode opens its menu too: play, watched or not, the whole season
- The sign-in shows both cinemas, KinoPub and VoKino, as tabs

## 1.3.0

- A second cinema: VoKino, for those who have an account there. The last button of the menu goes from one cinema to the other, and you stay signed in to both
- VoKino's films and series come from several sources, which you choose in the player. History, bookmarks, watched marks and the place in a film are those of your VoKino account
- At VoKino, when a film stands still too often or keeps breaking off, it goes on in a lower quality
- Skipping intros and credits works at VoKino too. Cinemeta, Stremio's open catalogue, is sent the series' name for it; the same switch in the settings turns it off
- Films in Dolby Vision had wrong colours, green and purple; now they're shown as they should be
- A file is no longer refused because one of its audio tracks can't be played on the TV

## 1.2.0

- The home screen and every other part of the menu show what they had the last time at once, posters included, and take in what's new from KinoPub meanwhile
- Hold OK on a title for a menu: play, bookmarks, the watchlist, watched, and out of Continue watching
- The whole description of a title: Up on its page
- A reminder in the last week of your KinoPub subscription, once a day
- The next episode begins a little sooner
- Large background pictures are read much faster from the second time on

## 1.1.0

- When the stream breaks off, the film goes on by itself from the same place
- When KinoPub's server doesn't send the video, KPuppy looks for another one that does and stays with it
- Skip intro and recap, and go to the next episode from the credits. The times come from [introdb.app](https://introdb.app), which is sent the series' IMDb number, the season and the episode. You can switch it off in the settings
- The language of voices and subtitles for all titles, in the settings
- Subtitles: size, position, background and delay, in the player
- A list of all episodes in the player
- Live TV: up and down change the channel, and the channels you watched last come first

## 1.0.0

KPuppy is a new app: native, drawn by the TV's graphics chip, with a new look and a new logo. It replaces the web app.

**New**

- A home screen with continue watching, your series, popular and new titles
- Title pages with ratings from KinoPub, Kinopoisk and IMDb, likes and dislikes, seasons and episodes, the trailer, similar titles, and other titles of the director and the actors
- A player that resumes where you stopped, with voices, subtitles, quality, the next episode, and the remote's Play, Pause and channel keys
- 4K, HDR and HEVC
- A catalogue with filters by genre, country, year, rating, 4K and finished series
- Search for titles, actors and directors, with a keyboard in both alphabets or the TV's own
- History, bookmark folders, collections and live TV
- English, Russian and German, after the language of the TV

**Good to know**

- You sign in once more after the update: a native app can't read the old app's sign-in.
- 4K, HDR and HEVC start switched off. Turn them on in the settings if your TV has them.
- Tested on webOS 4.5. Video on webOS 5 and later is written but has not been tried on a real TV. If it doesn't work for you, please open an issue.
