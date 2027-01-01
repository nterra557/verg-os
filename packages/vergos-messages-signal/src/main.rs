//! A Signal account for Messages, without any screen of its own.
//!
//! Requests come in as lines of JSON and what happens goes out the same way
//! (docs/messages-engines.md). It holds no words for people: errors and kinds
//! of message are named, and Messages has the sentence for each.

mod engine;
mod history;
mod shelf;
mod shown;

use std::io::{BufRead, Write};

use serde_json::Value;
use tokio::sync::mpsc;

pub fn say(event: &Value) {
    let mut out = std::io::stdout().lock();
    // Nobody is listening once Messages has gone, and then neither are we.
    if writeln!(out, "{event}").and_then(|()| out.flush()).is_err() {
        std::process::exit(0);
    }
}

fn main() {
    // The libraries log what they could not read, and that has people's
    // messages in it. sqlx logs slow statements, the database's key included.
    let mut logger = env_logger::Builder::new();
    logger.filter_level(log::LevelFilter::Off).filter_module("signal", log::LevelFilter::Warn);
    if let Ok(filter) = std::env::var("VERGOS_SIGNAL_LOG") {
        logger.parse_filters(&filter);
    }
    logger.filter_module("sqlx", log::LevelFilter::Off).init();

    let (sender, requests) = mpsc::unbounded_channel();
    std::thread::spawn(move || {
        for line in std::io::stdin().lock().lines() {
            let Ok(line) = line else { break };
            if let Ok(request) = serde_json::from_str::<Value>(&line)
                && sender.send(request).is_err()
            {
                break;
            }
        }
    });

    let runtime = tokio::runtime::Builder::new_current_thread().enable_all().build().expect("a runtime");
    // Deep futures, all of them on this thread.
    tokio::task::LocalSet::new().block_on(&runtime, engine::run(requests));
}
