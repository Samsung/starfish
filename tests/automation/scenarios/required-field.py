FIXTURE = 'form/index.html'
def run(b, origin):
    b.call('click', b.find('button', 'Submit'))
    b.expect_text('#validation', 'Name is required')
    b.expect_text('#result', '')
    b.call('fill', b.find('textbox', 'Name'), 'AutoStar')
    b.call('click', b.find('button', 'Submit'))
    b.expect_text('#result', 'Submitted: AutoStar')
