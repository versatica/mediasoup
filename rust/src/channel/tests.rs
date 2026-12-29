use super::serialize_message;
use mediasoup_sys::fbs;
use planus::{Builder, Offset};
use std::cell::RefCell;
use std::sync::mpsc;
use std::thread;

fn write_log(builder: &mut Builder) -> Offset<fbs::channel::ChannelSocketMessage> {
    let log = fbs::channel::ChannelSocketLog::create(builder, "hello");
    let body = fbs::channel::ChannelSocketMessageBody::create_channel_socket_log(builder, log);

    fbs::channel::ChannelSocketMessage::create(builder, body)
}

struct SerializeOnDrop(mpsc::Sender<Vec<u8>>);

impl Drop for SerializeOnDrop {
    fn drop(&mut self) {
        let _ = self.0.send(serialize_message(write_log));
    }
}

thread_local! {
    static ENTITY: RefCell<Option<SerializeOnDrop>> = const { RefCell::new(None) };
}

#[test]
fn message_is_serialized_while_the_thread_is_being_terminated() {
    let (sender, receiver) = mpsc::channel();

    thread::spawn(move || {
        // Initialized before the builder of the thread, so dropped after it.
        ENTITY.with(|entity| entity.replace(Some(SerializeOnDrop(sender))));
        serialize_message(write_log);
    })
    .join()
    .expect("Thread panicked");

    assert_eq!(
        receiver.recv().expect("Message not serialized"),
        serialize_message(write_log)
    );
}
