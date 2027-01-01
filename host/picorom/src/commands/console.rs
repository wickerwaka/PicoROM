use anyhow::{anyhow, Result};
use picolink::{find_pico, PicoLink, ReqPacket, RespPacket};
use std::collections::VecDeque;
use std::io::{ErrorKind, IsTerminal, Read, Write};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::mpsc::{sync_channel, Receiver, TryRecvError};
use std::sync::Arc;
use std::time::{Duration, Instant};

const REGISTERS_SIZE: u32 = 0x400;
const PENDING_OFFSET: u32 = 8;

// The PicoROM holds 32 bytes for the program to read. If it is sent more than it has space for then
// it stops handling USB until the program makes space, which also stops the output from the program,
// and it drops the input after 5 seconds. So the next packet is only sent once the pending register
// shows that the program has taken the last one. That can read as 0 with a byte still to be taken,
// if the program took the one before just as it arrived.
const MAX_SEND: usize = 32 - 1;

const MIN_CHECK_DELAY: Duration = Duration::from_millis(1);
const MAX_CHECK_DELAY: Duration = Duration::from_millis(16);

/// The parts of PicoLink that are used while the session is active
trait Link {
    fn submit(&mut self, packet: ReqPacket) -> Result<()>;
    fn send_pending(&mut self) -> Result<bool>;
    fn recv(&mut self, timeout: Duration) -> Result<Option<RespPacket>>;
}

impl Link for PicoLink {
    fn submit(&mut self, packet: ReqPacket) -> Result<()> {
        PicoLink::submit(self, packet)
    }

    fn send_pending(&mut self) -> Result<bool> {
        PicoLink::send_pending(self)
    }

    fn recv(&mut self, timeout: Duration) -> Result<Option<RespPacket>> {
        PicoLink::recv(self, Instant::now() + timeout)
    }
}

enum SendState {
    /// There is space for MAX_SEND bytes
    Ready,
    /// Ask whether the program has taken the last packet, at this time
    Check(Instant),
    /// Waiting for the answer
    Checking,
}

enum OnInputEnd {
    Exit,
    ExitWhenIdle(Duration),
    Continue,
}

/// Move data between the program and input/output until there is a reason to stop
fn transfer(
    link: &mut impl Link,
    addr: u32,
    input: &Receiver<Vec<u8>>,
    output: &mut impl Write,
    on_input_end: OnInputEnd,
    interrupted: &AtomicBool,
) -> Result<()> {
    let pending_addr = addr + PENDING_OFFSET;
    let mut queue: VecDeque<u8> = VecDeque::new();
    let mut input_ended = false;
    let mut state = SendState::Ready;
    let mut check_delay = MIN_CHECK_DELAY;
    let mut last_activity = Instant::now();

    while !interrupted.load(Ordering::Relaxed) {
        if queue.is_empty() && !input_ended {
            match input.try_recv() {
                Ok(data) => queue.extend(data),
                Err(TryRecvError::Empty) => {}
                Err(TryRecvError::Disconnected) => {
                    input_ended = true;
                    last_activity = Instant::now();
                }
            }
        }

        let all_taken = queue.is_empty() && matches!(state, SendState::Ready);
        if input_ended {
            match on_input_end {
                OnInputEnd::Exit if all_taken => return Ok(()),
                OnInputEnd::ExitWhenIdle(time) if last_activity.elapsed() >= time => {
                    if all_taken {
                        return Ok(());
                    }
                    return Err(anyhow!("The program did not read all of the input"));
                }
                _ => {}
            }
        }

        let mut wait = Duration::from_millis(10);
        if link.send_pending()? {
            wait = Duration::from_millis(1);
        } else {
            match state {
                SendState::Ready if !queue.is_empty() => {
                    let count = queue.len().min(MAX_SEND);
                    link.submit(ReqPacket::CommsData(queue.drain(..count).collect()))?;
                    check_delay = MIN_CHECK_DELAY;
                    state = SendState::Check(Instant::now());
                    wait = Duration::ZERO;
                }
                SendState::Check(time) => {
                    wait = time.saturating_duration_since(Instant::now());
                    if wait.is_zero() {
                        link.submit(ReqPacket::Read(pending_addr, 1))?;
                        state = SendState::Checking;
                        wait = Duration::from_millis(1);
                    }
                }
                _ => {}
            }
        }

        match link.recv(wait)? {
            Some(RespPacket::CommsData(data)) => {
                last_activity = Instant::now();
                match output.write_all(&data).and_then(|_| output.flush()) {
                    Err(e) if e.kind() == ErrorKind::BrokenPipe => return Ok(()),
                    x => x?,
                }
            }
            Some(RespPacket::ReadData(offset, data)) if offset == pending_addr => {
                if data.first() == Some(&0) {
                    last_activity = Instant::now();
                    state = SendState::Ready;
                } else {
                    state = SendState::Check(Instant::now() + check_delay);
                    check_delay = (check_delay * 2).min(MAX_CHECK_DELAY);
                }
            }
            Some(RespPacket::Error(msg, v0, v1)) => {
                return Err(anyhow!("Device error: '{}' [0x{:x}, 0x{:x}]", msg, v0, v1));
            }
            _ => {}
        }
    }

    Ok(())
}

/// Wait for the packet that was submitted to be taken. The device might need us to receive first.
fn finish_send(link: &mut impl Link) -> Result<()> {
    let deadline = Instant::now() + Duration::from_secs(1);
    while link.send_pending()? {
        if Instant::now() >= deadline {
            return Err(anyhow!("USB send timeout"));
        }
        link.recv(Duration::from_millis(1))?;
    }
    Ok(())
}

fn start_session(link: &mut PicoLink, addr: u32) -> Result<()> {
    link.send(ReqPacket::CommsStart(addr))?;

    // Anything that arrives before this is left over from an earlier session
    let deadline = Instant::now() + Duration::from_secs(1);
    while let Some(packet) = PicoLink::recv(link, deadline)? {
        match packet {
            RespPacket::Debug(msg, _, _) if msg.starts_with("Comms Started") => return Ok(()),
            RespPacket::Error(msg, _, _) => return Err(anyhow!("Device error: '{}'", msg)),
            _ => {}
        }
    }
    Err(anyhow!("The PicoROM did not start the debug link"))
}

fn end_session(link: &mut impl Link) -> Result<()> {
    finish_send(link)?;
    link.submit(ReqPacket::CommsEnd)?;
    finish_send(link)
}

fn check_addr(addr: u32, addr_mask: u32) -> Result<()> {
    if addr % REGISTERS_SIZE != 0 {
        return Err(anyhow!("Address 0x{:x} is not a multiple of 0x400", addr));
    }
    if addr > addr_mask {
        return Err(anyhow!(
            "Address 0x{:x} is outside of the ROM, the last address is 0x{:x}. \
             This is an address in the PicoROM, not a CPU address",
            addr,
            addr_mask
        ));
    }
    Ok(())
}

/// Reads stdin on a thread, because it blocks. The channel closes at the end of the input.
fn read_stdin() -> Receiver<Vec<u8>> {
    let (sender, receiver) = sync_channel(4);
    std::thread::spawn(move || {
        let mut stdin = std::io::stdin();
        let mut buffer = [0u8; 4096];
        loop {
            match stdin.read(&mut buffer) {
                Ok(0) => break,
                Ok(count) => {
                    if sender.send(buffer[..count].to_vec()).is_err() {
                        break;
                    }
                }
                Err(e) if e.kind() == ErrorKind::Interrupted => {}
                Err(e) => {
                    eprintln!("Could not read the input: {}", e);
                    break;
                }
            }
        }
    });
    receiver
}

/// The Windows console only accepts valid UTF-8, anything else is an error
struct WindowsConsole(std::io::Stdout);

impl Write for WindowsConsole {
    fn write(&mut self, data: &[u8]) -> std::io::Result<usize> {
        self.0.write_all(String::from_utf8_lossy(data).as_bytes())?;
        Ok(data.len())
    }

    fn flush(&mut self) -> std::io::Result<()> {
        self.0.flush()
    }
}

pub fn run(name: &str, addr: u32, idle_exit: Option<Duration>) -> Result<()> {
    let mut pico = find_pico(name)?;

    let addr_mask = pico.get_parameter("addr_mask")?;
    let addr_mask = clap_num::maybe_hex::<u32>(&addr_mask)
        .map_err(|e| anyhow!("Invalid addr_mask from device: {}: {}", addr_mask, e))?;
    check_addr(addr, addr_mask)?;

    // If the session was left open then the program would wait for us to read its output
    let interrupted = Arc::new(AtomicBool::new(false));
    let handler_interrupted = interrupted.clone();
    ctrlc::set_handler(move || handler_interrupted.store(true, Ordering::Relaxed))?;

    let interactive = std::io::stdin().is_terminal();
    let on_input_end = match idle_exit {
        Some(time) => OnInputEnd::ExitWhenIdle(time),
        None if interactive => OnInputEnd::Exit,
        None => OnInputEnd::Continue,
    };

    let stdout = std::io::stdout();
    let mut output: Box<dyn Write> = if cfg!(windows) && stdout.is_terminal() {
        Box::new(WindowsConsole(stdout))
    } else {
        Box::new(stdout)
    };

    start_session(&mut pico, addr)?;
    if interactive {
        eprintln!("Connected to '{}', Ctrl-C to exit.", name);
    }

    let result = transfer(
        &mut pico,
        addr,
        &read_stdin(),
        &mut output,
        on_input_end,
        &interrupted,
    );
    let end_result = end_session(&mut pico);
    result.and(end_result)
}

#[cfg(test)]
mod tests {
    use super::*;

    const ADDR: u32 = 0x1fc00;

    /// A PicoROM, and a program that echoes its input. Fails if it is sent more than it has space for.
    struct Echo {
        fifo: VecDeque<u8>,
        replies: VecDeque<RespPacket>,
        /// The program takes this many bytes each time that the host receives
        rate: usize,
        ended: bool,
    }

    impl Echo {
        fn new(rate: usize) -> Self {
            Echo {
                fifo: VecDeque::new(),
                replies: VecDeque::new(),
                rate,
                ended: false,
            }
        }
    }

    impl Link for Echo {
        fn submit(&mut self, packet: ReqPacket) -> Result<()> {
            match packet {
                ReqPacket::CommsData(data) => {
                    self.fifo.extend(data);
                    assert!(self.fifo.len() <= 32, "the PicoROM would block");
                }
                ReqPacket::Read(offset, 1) => {
                    assert_eq!(offset, ADDR + 8);
                    // 0 with one byte left is the worst case of the real register
                    let pending = (self.fifo.len() > 1) as u8;
                    self.replies
                        .push_back(RespPacket::ReadData(offset, vec![pending]));
                }
                ReqPacket::CommsEnd => self.ended = true,
                x => panic!("unexpected packet {:?}", x),
            }
            Ok(())
        }

        fn send_pending(&mut self) -> Result<bool> {
            Ok(false)
        }

        fn recv(&mut self, _timeout: Duration) -> Result<Option<RespPacket>> {
            let count = self.rate.min(self.fifo.len());
            if count > 0 {
                let data = self.fifo.drain(..count).collect();
                self.replies.push_back(RespPacket::CommsData(data));
            }
            Ok(self.replies.pop_front())
        }
    }

    fn input(data: &[u8]) -> Receiver<Vec<u8>> {
        let (sender, receiver) = sync_channel(1);
        sender.send(data.to_vec()).unwrap();
        receiver
    }

    fn when_idle() -> OnInputEnd {
        OnInputEnd::ExitWhenIdle(Duration::from_millis(100))
    }

    #[test]
    fn echo_is_complete_and_never_overfills() {
        let data: Vec<u8> = (0..5000u32).map(|x| (x * 7) as u8).collect();
        for rate in [5, 32] {
            let mut link = Echo::new(rate);
            let mut output = Vec::new();
            let interrupted = AtomicBool::new(false);
            transfer(
                &mut link,
                ADDR,
                &input(&data),
                &mut output,
                when_idle(),
                &interrupted,
            )
            .unwrap();
            assert_eq!(output, data);
            end_session(&mut link).unwrap();
            assert!(link.ended);
        }
    }

    #[test]
    fn unread_input_is_an_error() {
        let result = transfer(
            &mut Echo::new(0),
            ADDR,
            &input(b"hello\n"),
            &mut Vec::new(),
            when_idle(),
            &AtomicBool::new(false),
        );
        assert!(result.is_err());
    }

    #[test]
    fn interrupt_stops_the_transfer() {
        transfer(
            &mut Echo::new(0),
            ADDR,
            &input(b"hello\n"),
            &mut Vec::new(),
            OnInputEnd::Continue,
            &AtomicBool::new(true),
        )
        .unwrap();
    }

    #[test]
    fn address_is_checked() {
        assert!(check_addr(0x1fc00, 0x1ffff).is_ok());
        assert!(check_addr(0x1fc10, 0x1ffff).is_err());
        assert!(check_addr(0x3f800, 0x1ffff).is_err());
    }
}
